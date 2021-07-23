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
    int alloc_time = 10000;
    uintptr_t alloc_addr[alloc_time];
    printf("make list success\n");
    int size = 4096;
    for (int i = 0; i < alloc_time; i++) {
        alloc_addr[i] = (uintptr_t)pmm->alloc(size);
        pmm->alloc(7 KB);
        pmm->alloc(1 MB);
    }
    printf("first alloc success\n");
    for (int i = 0; i < alloc_time; i++) {
        pmm->free((void*)alloc_addr[i]);
    }
    printf("free success\n");
    for (int i = 0; i < alloc_time; i++) {
        pmm->alloc(size);
        // if (alloc_addr[i] != (uintptr_t)pmm->alloc(size)) {
        //     printf("error alloc at: %p\n", alloc_addr[i]);
        // }
    }
    printf("second alloc success\n");

    while (1)
        ;
}

MODULE_DEF(os) = {
    .init = os_init,
    .run = os_run,
};
