#include <common.h>
#include <devices.h>

irq_t *irq_head = NULL;
spinlock_t os_trap_lock;

#ifdef TEST
static inline task_t *task_alloc() { return pmm->alloc(sizeof(task_t)); }

static void tty_reader(void *arg)
{
    device_t *tty = dev->lookup(arg);
    char cmd[128], resp[128], ps[16];
    snprintf(ps, sizeof(ps), "(%s) $ ", (const char *)arg);
    while (1) {
        tty->ops->write(tty, 0, ps, strlen(ps));
        int nread = tty->ops->read(tty, 0, cmd, sizeof(cmd) - 1);
        if (nread < 0) nread = 0;
        cmd[nread] = '\0';
        snprintf(resp, sizeof(resp), "tty reader task: got %d character(s).\n", (int)strlen(cmd));
        tty->ops->write(tty, 0, resp, strlen(resp));
    }
}
#endif

#ifdef TEST_KMT

sem_t empty, fill;

void producer(void *arg)
{
    while (1) {
        kmt->sem_wait(&empty);
        putch('(');
        kmt->sem_signal(&fill);
    }
}
void consumer(void *arg)
{
    while (1) {
        kmt->sem_wait(&fill);
        putch(')');
        kmt->sem_signal(&empty);
    }
}

static inline task_t *task_alloc() { return pmm->alloc(sizeof(task_t)); }

#endif

// finish all necessary initialization
// 只在系统启动时被启动的第一个处理器调用，不用担心数据竞争
static void os_init()
{
    kmt->spin_init(&os_trap_lock, "os_trap_lock");

    pmm->init();
    if (DEBUG) printf("pmm init finished\n");
    kmt->init();
    if (DEBUG) printf("kmt init finished\n");

#ifdef TEST_KMT
    kmt->sem_init(&empty, "empty", 5);  // 缓冲区大小为 5
    kmt->sem_init(&fill, "fill", 0);
    for (int i = 0; i < 4; i++)  // 4 个生产者
        kmt->create(task_alloc(), "producer", producer, NULL);
    for (int i = 0; i < 5; i++)  // 5 个消费者
        kmt->create(task_alloc(), "consumer", consumer, NULL);
#endif

#ifdef TEST
    dev->init();
    if (DEBUG) printf("dev init finished\n");
    kmt->create(task_alloc(), "tty_reader", tty_reader, "tty1");
    kmt->create(task_alloc(), "tty_reader", tty_reader, "tty2");
#endif

    vfs->init();
    if (DEBUG) printf("vfs init finished\n");

    if (DEBUG) printf("init finished\n");
}

// OS启动后每个处理器都必须执行的代码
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

    if (DEBUG) printf("begin to run\n");

    iset(true);

    while (1) {
        yield();
    }
}

// 中断/异常处理程序的唯一入口
// 在调用前 AM 已将所有寄存器保存到堆栈上，返回后恢复 trap 返回的寄存器现场
// os->trap()是被并行执行的，要用锁且小心管理中断标志位
static Context *os_trap(Event ev, Context *context)
{
    kmt->spin_lock(&os_trap_lock);
    Context *next = NULL;
    for (irq_t *h = irq_head; h != NULL; h = h->next) {
        if (h->event == EVENT_NULL || h->event == (int)ev.event) {
            Context *r = h->handler(ev, context);
            panic_on(r && next, "returning multiple contexts");
            if (r) next = r;
        }
    }
    panic_on(!next, "returning NULL context");
    // panic_on(sane_context(next), "returning to invalid context");
    kmt->spin_unlock(&os_trap_lock);
    return next;
}

// 注册一个在中断时调用的 callback
// seq 决定了 handler 被调用的顺序，seq 小的 handler 先被调用
// 当 event == EVENT_NULL 时，在任何中断/异常时都调用 handler
// 允许一个且仅一个 handler 返回一个 Context，在中断返回时恢复到这个 conetxt
// 不需要实现成线程/中断安全的
static void on_irq(int seq, int event, handler_t handler)
{
    irq_t *new_irq = (irq_t *)pmm->alloc(sizeof(irq_t));
    panic_on(new_irq == NULL, "out of memory allocating irq");
    new_irq->seq = seq;
    new_irq->event = event;
    new_irq->handler = handler;
    new_irq->next = NULL;
    if (irq_head == NULL) {
        irq_head = new_irq;
    } else {
        irq_t *irq_ptr = irq_head;
        if (new_irq->seq < irq_ptr->seq) {
            new_irq->next = irq_ptr;
            irq_head = new_irq;
        } else {
            while ((irq_ptr->next != NULL) && (irq_ptr->next->seq < new_irq->seq)) {
                irq_ptr = irq_ptr->next;
            }
            new_irq->next = irq_ptr->next;
            irq_ptr->next = new_irq;
        }
    }
    if (DEBUG) printf("register callback: seq = %d, event = %d\n", new_irq->seq, new_irq->event);
}

MODULE_DEF(os) = {
    .init = os_init,
    .run = os_run,
    .trap = os_trap,
    .on_irq = on_irq,
};
