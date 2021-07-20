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
    // void* addr = pmm->alloc(3 KB);
    // if (addr == NULL)
    //     printf("alloc failed\n");
    // else
    //     printf("alloc address: %p", addr);

    while (1)
        ;
}

MODULE_DEF(os) = {
    .init = os_init,
    .run = os_run,
};
