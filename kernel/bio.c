// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.


#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define BUCKET 13

static uint
hash(uint blockno)
{
  return blockno % BUCKET;
}

struct {
  struct spinlock lock[BUCKET];
  struct buf buf[NBUF];

  // Linked list of all buffers, through prev/next.
  // Sorted by how recently the buffer was used.
  // head.next is most recent, head.prev is least.
  struct buf head[BUCKET];
} bcache;

void
binit(void)
{
  struct buf *b;

  for (int i = 0; i < BUCKET; i++) {
    initlock(&bcache.lock[i], "bcache");
    // LRU 
    bcache.head[i].prev = &bcache.head[i];
    bcache.head[i].next = &bcache.head[i];
  }

  // initlock(&bcache.lock, "bcache");

  // Create linked list of buffers
  // bcache.head.prev = &bcache.head;
  // bcache.head.next = &bcache.head;
  for(b = bcache.buf; b < bcache.buf+NBUF; b++){ 
    b->next = bcache.head[hash(b - bcache.buf)].next;
    b->prev = &bcache.head[hash(b - bcache.buf)];
    initsleeplock(&b->lock, "buffer");
    bcache.head[hash(b - bcache.buf)].next->prev = b;
    bcache.head[hash(b - bcache.buf)].next = b;

  }
}

// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;

  acquire(&bcache.lock[hash(blockno)]);

  // Is the block already cached?
  for(b = bcache.head[hash(blockno)].next; b != &bcache.head[hash(blockno)]; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.lock[hash(blockno)]);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // Not cached.
  // Recycle the least recently used (LRU) unused buffer.
  for(b = bcache.head[hash(blockno)].prev; b != &bcache.head[hash(blockno)]; b = b->prev){
    if(b->refcnt == 0) {
      b->dev = dev;
      b->blockno = blockno;
      b->valid = 0;
      b->refcnt = 1;

      b->next->prev = b->prev;
      b->prev->next = b->next;
      b->next = bcache.head[hash(blockno)].next;
      b->prev = &bcache.head[hash(blockno)];
      bcache.head[hash(blockno)].next->prev = b;
      bcache.head[hash(blockno)].next = b;

      release(&bcache.lock[hash(blockno)]);
      acquiresleep(&b->lock);
      return b;
    }
  }

  release(&bcache.lock[hash(blockno)]); 

  // 需要偷桶
  struct buf *stolen_buf = 0;
  for (int i = 0; i < BUCKET; i++) {
    uint steal_h = (hash(blockno) + i + 1) % BUCKET; 
    if (steal_h == hash(blockno)) continue; 

    acquire(&bcache.lock[steal_h]);

    for (b = bcache.head[steal_h].prev; b != &bcache.head[steal_h]; b = b->prev) {
      if (b->refcnt == 0) {
        stolen_buf = b;
        stolen_buf->refcnt = 1;
        
        stolen_buf->next->prev = stolen_buf->prev;
        stolen_buf->prev->next = stolen_buf->next;

        stolen_buf->dev = dev;
        stolen_buf->blockno = blockno; 
        stolen_buf->valid = 0;
        
        break; // 找到一个就停止
      }
    }
    
    release(&bcache.lock[steal_h]);

    if (stolen_buf) {
      // 成功窃取
      acquire(&bcache.lock[hash(blockno)]); // 重新获取目标桶的锁

      stolen_buf->next = bcache.head[hash(blockno)].next;
      stolen_buf->prev = &bcache.head[hash(blockno)];
      bcache.head[hash(blockno)].next->prev = stolen_buf;
      bcache.head[hash(blockno)].next = stolen_buf;
      release(&bcache.lock[hash(blockno)]);
      
      acquiresleep(&stolen_buf->lock);
      return stolen_buf;
    }
  }
  // 偷也没偷到
  panic("bget: no buffers");
}

// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
// Move to the head of the most-recently-used list.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  acquire(&bcache.lock[hash(b -> blockno)]);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    b->next->prev = b->prev;
    b->prev->next = b->next;
    b->next = bcache.head[hash(b -> blockno)].next;
    b->prev = &bcache.head[hash(b -> blockno)];
    bcache.head[hash(b -> blockno)].next->prev = b;
    bcache.head[hash(b -> blockno)].next = b;
  }
  release(&bcache.lock[hash(b -> blockno)]);
}

void
bpin(struct buf *b) {
  acquire(&bcache.lock[hash(b -> blockno)]);
  b->refcnt++;
  release(&bcache.lock[hash(b -> blockno)]);
}

void
bunpin(struct buf *b) {
  acquire(&bcache.lock[hash(b -> blockno)]);
  b->refcnt--;
  release(&bcache.lock[hash(b -> blockno)]);
}


