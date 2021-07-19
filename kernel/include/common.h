#include <kernel.h>
#include <klib-macros.h>
#include <klib.h>
#include <stdbool.h>

#define KB *(1 << 10)
#define MB *(1 << 20)
#define GB *(1 << 30)

#define MAX_CPU 8
#define SIZE_KIND 14

#define PAGE_SIZE (5 KB)
#define HDR_SIZE (1 KB)

/*
addr: 结构体中某个成员变量的地址
type: 结构体的原型
field: 结构体的某个成员
*/
#define CONTAINING_RECORD(addr, type, field) ((type *)((unsigned char *)addr - (unsigned long)&((type *)0)->field))
#define align(_data, _standard) (((_data + _standard - 1) / _standard) * _standard)

typedef struct spinlock {
    intptr_t locked;
} spinlock_t;

typedef struct listhead {
    struct listhead *prev;
    struct listhead *next;
} list_head;

// obj_size表示对象大小为1,2,4,8,16...1024,2048,4096字节
typedef union page {
    struct {
        spinlock_t lock;      // 锁，用于串行化分配和并发的 free
        int obj_cnt;          // 页面中已分配的对象数，减少到 0 时回收页面
        int obj_size;         // 页面中对象大小
        int cpu_id;           // 页面所属的cpu
        list_head list;       // 属于同一个线程的页面的链表
        void *data_ptr;       // 指向数据开始位置
        uint64_t bitmap[64];  // 64 * 64 = 4096 bits = 512 bytes
    };                        // 匿名结构体
    struct {
        uint8_t header[HDR_SIZE];
        uint8_t data[PAGE_SIZE - HDR_SIZE];
    } __attribute__((packed));
} page_t;