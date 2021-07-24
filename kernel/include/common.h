#ifndef COMMON_H__
#define COMMON_H__

#include <kernel.h>
#include <klib-macros.h>
#include <klib.h>
#include <stdbool.h>

#define DEBUG 0
//#define TEST

#define KB *(1 << 10)
#define MB *(1 << 20)
#define GB *(1 << 30)

#define MAX_CPU 8
// 0~12为页面内的slab分配，13为large memory分配
#define SIZE_KIND 13

#define PAGE_SIZE (4 KB)
#define HDR_SIZE (1 KB)

/*
addr: 结构体中某个成员变量的地址
type: 结构体的原型
field: 结构体的某个成员
*/
#define CONTAINING_RECORD(addr, type, field) ((type *)((unsigned char *)addr - (unsigned long)&((type *)0)->field))

#define align(data, standard) (((data + standard - 1) / standard) * standard)

typedef struct spinlock {
    int locked;
} spinlock_t;

typedef struct listhead {
    struct listhead *prev;
    struct listhead *next;
    // struct listhead *layer;  // 用于 obj 链，创建 free 的二维链表
    int page_num;  // 用于 obj 链，记录后面跟着多少页面
} list_head;

// obj_size表示对象大小为1,2,4,8,16...1024,2048,4096字节
// 将页面头和页面数据分开，对页面头集中管理
typedef struct page {
    spinlock_t lock;      // 锁，用于串行化分配和并发的 free
    int obj_cnt;          // 页面中已分配的对象数，减少到 0 时回收页面
    int obj_size;         // 页面中对象大小
    int cpu_id;           // 页面所属的cpu
    list_head thd_list;   // 属于同一个线程的页面的链表
    list_head obj_list;   // 属于同一个对象的链表，用于链接 large memory 的各个页面
    uintptr_t data_ptr;   // 指向数据开始位置
    uint64_t bitmap[64];  // 64 * 64 = 4096 bits = 512 bytes
} page_t;

typedef struct task {
} task_t;
typedef struct semaphore {
} sem_t;

#endif