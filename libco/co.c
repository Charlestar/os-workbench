#include "co.h"

#include <assert.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// #define LIBCO_DEBUG
#define STACK_SIZE (64 * 1024)  // 64 KiB

enum co_status {
    CO_NEW = 1,  // Newly created, not yet started
    CO_RUNNING,  // Runnable / currently running
    CO_WAITING,  // Blocked in co_wait
    CO_DEAD,     // Finished, awaiting co_wait cleanup
};

struct co {
    char name[64];
    void (*func)(void *);
    void *arg;

    enum co_status status;
    struct co *waiter;
    jmp_buf context;
    uint8_t stack[STACK_SIZE] __attribute__((aligned(16)));
};

static struct co *current = NULL;
static struct co *main_co = NULL;
static struct co **co_list = NULL;
static size_t co_cnt = 0;
static size_t co_cap = 0;

static void co_list_push(struct co *co)
{
    if (co_cnt == co_cap) {
        size_t new_cap = (co_cap == 0) ? 128 : co_cap * 2;
        struct co **new_list = realloc(co_list, new_cap * sizeof(struct co *));
        assert(new_list != NULL);
        co_list = new_list;
        co_cap = new_cap;
    }
    co_list[co_cnt++] = co;
}

__attribute__((constructor)) static void co_init(void)
{
    main_co = calloc(1, sizeof(struct co));
    assert(main_co != NULL);

    snprintf(main_co->name, sizeof(main_co->name), "main");
    main_co->status = CO_RUNNING;

    co_list_push(main_co);
    current = main_co;

    srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
}

__attribute__((destructor)) static void co_cleanup(void)
{
    for (size_t i = 0; i < co_cnt; i++) {
        if (co_list[i] != NULL && (co_list[i] == main_co || co_list[i] != current)) {
            free(co_list[i]);
        }
    }
    free(co_list);
    co_list = NULL;
    co_cnt = 0;
    co_cap = 0;
    current = NULL;
    main_co = NULL;
}

static void __attribute__((noreturn)) wrapper(struct co *co)
{
    co->status = CO_RUNNING;
    co->func(co->arg);
    co->status = CO_DEAD;
    if (co->waiter != NULL) {
        co->waiter->status = CO_RUNNING;
    }
    co_yield();
    abort();
}

struct co *co_start(const char *name, void (*func)(void *), void *arg)
{
#ifdef LIBCO_DEBUG
    printf("Enter co_start(), starting %s\n", name ? name : "(null)");
#endif
    assert(func != NULL);
    struct co *new_co = calloc(1, sizeof(struct co));
    assert(new_co != NULL);

    snprintf(new_co->name, sizeof(new_co->name), "%s", name ? name : "");
    new_co->func = func;
    new_co->arg = arg;
    new_co->status = CO_NEW;

    co_list_push(new_co);
    return new_co;
}

void co_wait(struct co *co)
{
    if (co == NULL) return;
#ifdef LIBCO_DEBUG
    printf("Enter co_wait(), waiting %s, waiter is %s.\n", co->name, current->name);
#endif
    if (co->status != CO_DEAD) {
        co->waiter = current;
        current->status = CO_WAITING;
        while (co->status != CO_DEAD) {
            co_yield();
        }
        current->status = CO_RUNNING;
    }
    assert(co->status == CO_DEAD);

    for (size_t i = 0; i < co_cnt; i++) {
        if (co_list[i] == co) {
            co_list[i] = co_list[--co_cnt];
            co_list[co_cnt] = NULL;
            break;
        }
    }
    free(co);
}

/* Switch to a fresh 16-byte-aligned coroutine stack and call entry(arg).
 * Using `call` preserves SysV ABI entry alignment:
 * - x86-64: rsp % 16 == 8 upon entering entry()
 * - i386:   esp % 16 == 12 upon entering entry(), with [esp + 4] == arg (16-byte aligned) */
static void __attribute__((noreturn)) stack_switch_call(void *sp, void *entry, uintptr_t arg)
{
    asm volatile(
#if defined(__x86_64__)
        "movq %0, %%rsp\n\t"
        "movq %2, %%rdi\n\t"
        "call *%1\n\t"
        :
        : "c"((uintptr_t)sp), "d"(entry), "a"(arg)
        : "rdi", "memory"
#else
        "movl %0, %%esp\n\t"
        "movl %2, (%%esp)\n\t"
        "call *%1\n\t"
        :
        : "c"((uintptr_t)sp), "d"(entry), "a"(arg)
        : "memory"
#endif
    );
    __builtin_unreachable();
}

void co_yield(void)
{
#ifdef LIBCO_DEBUG
    printf("Enter co_yield(), current co: %s\n", current->name);
#endif
    if (setjmp(current->context) == 0) {
        size_t runnable = 0;
        for (size_t i = 0; i < co_cnt; i++) {
            if (co_list[i]->status == CO_NEW || co_list[i]->status == CO_RUNNING) {
                runnable++;
            }
        }
        assert(runnable > 0);

        size_t target = (size_t)rand() % runnable;
        struct co *next = NULL;
        for (size_t i = 0; i < co_cnt; i++) {
            if (co_list[i]->status == CO_NEW || co_list[i]->status == CO_RUNNING) {
                if (target == 0) {
                    next = co_list[i];
                    break;
                }
                target--;
            }
        }
        assert(next != NULL);
        current = next;

        if (current->status == CO_RUNNING) {
#ifdef LIBCO_DEBUG
            printf("Resume running co: %s\n", current->name);
#endif
            longjmp(current->context, 1);
        } else {
#ifdef LIBCO_DEBUG
            printf("Start new co: %s\n", current->name);
#endif
            uintptr_t sp = ((uintptr_t)(current->stack + sizeof(current->stack)) - 16) & ~(uintptr_t)0xF;
            stack_switch_call((void *)sp, (void *)wrapper, (uintptr_t)current);
        }
    }
}
