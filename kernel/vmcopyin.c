#include "param.h"
#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "spinlock.h"
#include "proc.h"

//
// This file contains copyin_new() and copyinstr_new(), the
// replacements for copyin and coyinstr in vm.c.
//

static struct stats {
  int ncopyin;
  int ncopyinstr;
} stats;

int statscopyin(char *buf, int sz) {
  int n;
  n = snprintf(buf, sz, "copyin: %d\n", stats.ncopyin);
  n += snprintf(buf + n, sz, "copyinstr: %d\n", stats.ncopyinstr);
  return n;
}

// Copy from user to kernel.
// Copy len bytes to dst from virtual address srcva in a given page table.
// Return 0 on success, -1 on error.
int copyin_new(pagetable_t pagetable, char *dst, uint64 srcva, uint64 len) {
  struct proc *p = myproc();

  if (srcva >= p->sz || srcva + len >= p->sz || srcva + len < srcva) return -1;
  uint64 s = r_sstatus();      // 保存 sstatus
  w_sstatus(s | SSTATUS_SUM);
  
  memmove((void *)dst, (void *)srcva, len); 
  
  w_sstatus(s); // 恢复 sstatus
  stats.ncopyin++; 
  return 0;
}

// Copy a null-terminated string from user to kernel.
// Copy bytes to dst from virtual address srcva in a given page table,
// until a '\0', or max.
// Return 0 on success, -1 on error.
int copyinstr_new(pagetable_t pagetable, char *dst, uint64 srcva, uint64 max) {
  struct proc *p = myproc();
  char *s_user = (char *)srcva;

  stats.ncopyinstr++;
  uint64 s = r_sstatus();      
  w_sstatus(s | SSTATUS_SUM); 
  
  // char *s_user = (char *)srcva; 
  int got_null = 0;

  // 检查 p->sz）
  for (int i = 0; i < max; i++) {
    if(srcva + i >= p->sz) { // 检查是否越界
      break; // 到达用户内存末尾 不ok
    }
    
    dst[i] = s_user[i];
    
    if (s_user[i] == '\0') {
      got_null = 1;
      break;
    }
  }
  
  w_sstatus(s);
  // for (int i = 0; i < max && srcva + i < p->sz; i++) {
  //   dst[i] = s_user[i];
  //   if (s_user[i] == '\0') return 0;
  // }
  // return -1;

  return got_null ? 0 : -1;
}
