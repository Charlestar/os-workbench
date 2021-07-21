#include <common.h>

// finish all necessary initialization
static void os_init() { pmm->init(); }

static void os_run()
{
    // for (const char *s = "Hello World from CPU #*\n"; *s; s++) {
    //     putch(*s == '*' ? '0' + cpu_current() : *s);
    // }
    // while (1)
    //     ;
    void* addr = NULL;
    int size = 1;
    for (int i = 0; i < 10; i++) {
        size <<= 1;
        addr = pmm->alloc(size);
        printf("alloc address: %p\n", addr);
    }
    pmm->free(addr);
    printf("free address: %p\n", addr);
    addr = pmm->alloc(size);
    printf("realloc address: %p\n", addr);

    while (1)
        ;
}

MODULE_DEF(os) = {
    .init = os_init,
    .run = os_run,
};
