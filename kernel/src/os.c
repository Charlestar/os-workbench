#include <common.h>

// finish all necessary initialization
static void os_init()
{
    pmm->init();
    kmt->init();
#ifdef TEST
    dev->init();
#endif
}

static void os_run()
{
    // -------------------init test-------------------- //
    // for (const char *s = "Hello World from CPU #*\n"; *s; s++) {
    //     putch(*s == '*' ? '0' + cpu_current() : *s);
    // }
    // while (1)
    //     ;

    // -------------------pmm test-------------------- //
    // int alloc_time = 10000;
    // uintptr_t alloc_addr[3];
    // printf("begin\n");
    // for (int i = 0; i < alloc_time; i++) {
    //     alloc_addr[0] = (uintptr_t)pmm->alloc(rand());
    //     alloc_addr[1] = (uintptr_t)pmm->alloc(rand());
    //     alloc_addr[2] = (uintptr_t)pmm->alloc(rand());
    //     int free_num = rand() % 3;
    //     pmm->free((void*)alloc_addr[free_num]);
    // }
    // printf("end\n");

    iset(true);

    while (1)
        ;
}

MODULE_DEF(os) = {
    .init = os_init,
    .run = os_run,
};
