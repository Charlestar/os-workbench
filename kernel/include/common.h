#ifndef COMMON_H__
#define COMMON_H__

#include <kernel.h>
#include <klib-macros.h>
#include <klib.h>
#include <limits.h>

// #include <stdbool.h>
// #include <time.h>

#define DEBUG 0
#define DEBUG_PMM 0
#define DEBUG_KMT 0
// #define TEST_KMT
#define TEST
// #define TRIVIAL_PMM

#define KB *(1 << 10)
#define MB *(1 << 20)
#define GB *(1 << 30)

#define MAX_CPU 8
// 0~12为页面内的slab分配，大内存因为不涉及细分，不单独记录
#define SIZE_KIND 13
#define MAX_SEM_TASK 32
#define MAX_FD 16

#define PAGE_SIZE (4 KB)
#define HDR_SIZE (1 KB)

// zzcc 的 MAGIC 值
#define MAGIC 0x7a7a6363

/*
addr: 结构体中某个成员变量的地址
type: 结构体的原型
field: 结构体的某个成员
*/
#define CONTAINING_RECORD(addr, type, field) ((type *)((unsigned char *)addr - (unsigned long)&((type *)0)->field))

#define align(data, standard) (((data + standard - 1) / standard) * standard)

// 将上锁时的中断状态存储在 interrupt 中，这样正确性的前提是永远按照ABBA式上锁解锁
typedef struct spinlock {
    const char *name;
    int locked;
    int cpu_id;
    bool interrupt;
} spinlock_t;

typedef struct listhead {
    struct listhead *prev;
    struct listhead *next;
    // struct listhead *layer;  // 用于 obj 链，创建 free 的二维链表
    int node_num;  // 在 pmm 中用于 obj 链，记录后面跟着多少页面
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

typedef struct file_descriptor {
    uint32_t inode;    // 文件的inode编号
    uint32_t *offset;  // 文件游标相对文件开头的总偏移量
    bool used;
} fd_t;

enum { TASK_BLOCKED, TASK_SLEEPING, TASK_RUNNING } task_status;

// 使用union和4096，保证一个 task 占据一个页面，利于 pmm 创建和维护
// 由于不拷贝 kernel.h 必须实现成 struct，相当与多嵌套了一层
typedef struct task {
    union {
        struct {
            int status;
            int pid;
            int cpu_id;
            const char *name;
            fd_t fd[MAX_FD];      // 文件描述符列表
            uint32_t path_inode;  // 当前工作路径的 inode 编号
            list_head list;
            Context *context;
            uint32_t canary;
        };
        uint8_t stack[4096];
    };
} task_t;

typedef struct semaphore {
    const char *name;
    struct spinlock lock;
    int value;
    struct task *task_list[MAX_SEM_TASK];
    int task_num;
} sem_t;

typedef struct irq {
    int seq;
    int event;
    handler_t handler;
    struct irq *next;
} irq_t;

#endif