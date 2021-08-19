#include "co.h"

#include <assert.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// #define LIBCO_DEBUG
#define STACK_SIZE 64 * 1024  // 64 KIB

enum co_status {
    CO_NEW = 1,  // 新创建，还未执行过
    CO_RUNNING,  // 已经执行过
    CO_WAITING,  // 在 co_wait 上等待
    CO_DEAD,     // 已经结束，但还未释放资源
};
struct co {
    char name[64];
    void (*func)(void *);  // co_start 指定的入口地址和参数
    void *arg;

    enum co_status status;      // 协程的状态
    struct co *waiter;          // 是否有其他协程在等待当前协程
    jmp_buf context;            // 寄存器现场 (setjmp.h)
    uint8_t stack[STACK_SIZE];  // 协程的堆栈
};

struct co *current = NULL;
struct co *co_list[128];
int co_ptr = 0;

// void debug_log()
// {
//     for (int i = 0; i < co_ptr; i++) {
//         printf("Thread: %s, status: %d\n", co_list[i]->name, co_list[i]->status);
//     }
//     printf("\n");
//     printf("Current Thread: %s, status: %d\n", current->name, current->status);
// }

__attribute__((constructor)) void init()
{
    memset(co_list, 0, sizeof(co_list));

    struct co *main_co = malloc(sizeof(struct co));
    memset(main_co, 0, sizeof(struct co));

    memcpy(main_co->name, "main", strlen("main"));
    main_co->status = CO_RUNNING;

    co_list[co_ptr++] = main_co;
    current = main_co;

    time_t t;
    srand((unsigned)time(&t));
}

__attribute__((destructor)) void clean()
{
    assert(!strcmp(current->name, "main"));
    free(current);
}

void wrapper(struct co *co)
{
    co->status = CO_RUNNING;
    co->func(co->arg);
    co->status = CO_DEAD;
    if (co->waiter != NULL) {
        co->waiter->status = CO_RUNNING;
    }
    co_yield();
}

struct co *co_start(const char *name, void (*func)(void *), void *arg)
{
#ifdef LIBCO_DEBUG
    printf("Enter co_start(), starting %s\n", name);
#endif
    struct co *new_co = malloc(sizeof(struct co));
    memset(new_co, 0, sizeof(struct co));

    memcpy(new_co->name, name, strlen(name));
    new_co->func = func;
    new_co->arg = arg;
    new_co->status = CO_NEW;

    co_list[co_ptr++] = new_co;
    return new_co;
}

// 返回前需要free掉co
void co_wait(struct co *co)
{
#ifdef LIBCO_DEBUG
    printf("Enter co_wait(), waitting %s, waiter is %s.\n", co->name, current->name);
#endif
    co->waiter = current;
    current->status = CO_WAITING;
    while (co->status != CO_DEAD) {
        co_yield();
    }
    assert(co->status == CO_DEAD);
    co->waiter->status = CO_RUNNING;

    for (int i = 0; i < co_ptr; i++) {
        if (co_list[i] == co) {
            co_list[i] = co_list[--co_ptr];
            co_list[co_ptr + 1] = NULL;
        }
    }
    free(co);
}

/* 实现寄存器现场切换 */
static inline void stack_switch_call(void *sp, void *entry, uintptr_t arg)
{
    asm volatile(
#if __x86_64__
        "movq %0, %%rsp; movq %2, %%rdi; jmp *%1"
        :
        : "b"((uintptr_t)sp), "d"(entry), "a"(arg)
#else
        "movl %0, %%esp; movl %2, 4(%0); jmp *%1"
        :
        : "b"((uintptr_t)sp - 8), "d"(entry), "a"(arg)
#endif
    );
}

// 暂时放弃执行当前协程，并随机选择一个可运行的协程
void co_yield()
{
#ifdef LIBCO_DEBUG
    printf("Enter co_yield(), current co: %s\n", current->name);
#endif
    int val = setjmp(current->context);
    if (val == 0) {  // 需要选择下一个待运行的协程 (修改 current)，并切换
        while (1) {
            int rand = random() % co_ptr;
            if (CO_NEW == co_list[rand]->status || CO_RUNNING == co_list[rand]->status) {
                current = co_list[rand];
                break;
            }
        }

        if (CO_RUNNING == current->status) {
#ifdef LIBCO_DEBUG
            printf("Deal running co:, current co: %s\n", current->name);
#endif
            longjmp(current->context, 0);
        } else if (CO_NEW == current->status) {
#ifdef LIBCO_DEBUG
            printf("Deal new co:, current co: %s\n", current->name);
#endif
            uintptr_t sp = (uintptr_t)((uintptr_t)current->stack + sizeof(current->stack));
            // sp = (sp >> 4) << 4;
            stack_switch_call((void *)sp, wrapper, (uintptr_t)current);
        }

    } else {  // 代表了寄存器现场的恢复，因此不必做任何操作，直接返回即可。
        return;
    }
}