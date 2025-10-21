// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct kmem{
  struct spinlock lock;
  struct run *freelist;
} ;
struct kmem kmems[NCPU];

void kinit() {

  for (int i = 0; i < NCPU; i++) {
    initlock(&kmems[i].lock, "kmem");
    kmems[i].freelist = 0; // 空闲链表
  }
  freerange(end, (void *)PHYSTOP);

  // initlock(&kmem.lock, "kmem");
  // freerange(end, (void *)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char *)PGROUNDUP((uint64)pa_start);
  // for (; p + PGSIZE <= (char *)pa_end; p += PGSIZE) kfree(p);
  int i = 0;
  for (; p + PGSIZE <= (char *)pa_end; p += PGSIZE) {
    struct run *r = (struct run *)p;
    int cpu_id = i % NCPU; 
    
    r->next = kmems[cpu_id].freelist;
    kmems[cpu_id].freelist = r;
    
    i++;
  }
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  // acquire(&kmem.lock);
  // r->next = kmem.freelist;
  // kmem.freelist = r;
  // release(&kmem.lock);
  push_off(); 
  int cpu_id = cpuid(); 

  acquire(&kmems[cpu_id].lock);
  r->next = kmems[cpu_id].freelist;
  kmems[cpu_id].freelist = r;
  release(&kmems[cpu_id].lock);
  
  pop_off();
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;
  push_off(); 
  int cpu_id = cpuid();

  acquire(&kmems[cpu_id].lock);
  r = kmems[cpu_id].freelist;
  if (r) kmems[cpu_id].freelist = r->next;
  release(&kmems[cpu_id].lock);

  // if (r) memset((char *)r, 5, PGSIZE);  // fill with junk
  // return (void *)r;
  if (r) {
    pop_off();
    memset((char *)r, 5, PGSIZE); 
    return (void *)r;
  }

  // 从其他CPU窃取
  for (int i = 1; i < NCPU; i++) {
    int steal_cpu = (cpu_id + i) % NCPU; 

    acquire(&kmems[steal_cpu].lock);
    r = kmems[steal_cpu].freelist;
    if (r) kmems[steal_cpu].freelist = r->next;
    release(&kmems[steal_cpu].lock);

    if (r) {
      pop_off();
      memset((char *)r, 5, PGSIZE); 
      return (void *)r;
    }
  }

  pop_off(); 
  return 0; 
}
