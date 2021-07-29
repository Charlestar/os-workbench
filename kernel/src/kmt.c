#include <common.h>

#define current currents[cpu_current()]
#define current_head task_head[cpu_current()]

#define chk_canary(value) assert(MAGIC == (uint32_t)value);

spinlock_t task_lock;

task_t *currents[MAX_CPU];
// TODO 这样如果在init中创建，就全绑定在0号CPU上了，别的 CPU 无法执行
task_t *task_head[MAX_CPU];

// 寄存器现场保存
static Context *kmt_context_save(Event ev, Context *context)
{
    assert(ienabled() == false);
    kmt->spin_lock(&task_lock);
    assert(current != NULL);
    current->context = context;
    chk_canary(current->canary);
    kmt->spin_unlock(&task_lock);
    return NULL;
}

// 执行调度程序
static Context *kmt_schedule(Event ev, Context *context)
{
    assert(ienabled() == false);
    // if (DEBUG) printf("begin kmt schedule\n");
    kmt->spin_lock(&task_lock);

    int task_num = current_head->list.node_num;
    list_head *list = current_head->list.next;
    while (1) {
        int jump_num = rand() % task_num;
        for (int i = 0; i < jump_num; i++) list = list->next;
        task_t *task = CONTAINING_RECORD(list, task_t, list);
        if (task->status == TASK_RUNNABLE) {
            current->status = TASK_RUNNABLE;
            current = task;
            current->status = TASK_RUNNING;
            break;
        }
    }

    // bool flag = false;
    // if (current && current->list.next) {
    //     list_head *list = current->list.next;
    //     while (list) {
    //         task_t *task = CONTAINING_RECORD(list, task_t, list);
    //         if (task->status == TASK_RUNNABLE) {
    //             current = task;
    //             flag = true;
    //             break;
    //         }
    //         list = list->next;
    //     }
    // }
    // if (!flag) {
    //     task_t *now = current_head;
    //     list_head *list = now->list.next;
    //     while (list && list != &current->list) {
    //         now = CONTAINING_RECORD(list, task_t, list);
    //         if (now->status == TASK_RUNNABLE) {
    //             current = now;
    //             flag = true;
    //             break;
    //         }
    //         list = list->next;
    //     }
    // }
    // if (!flag) {
    //     current = current;
    // }
    chk_canary(current->canary);
    kmt->spin_unlock(&task_lock);
    if (DEBUG) printf("task %s scheduled to cpu %d\n", current->name, current->cpu_id);

    return current->context;
}

// os_run() 已经写明了，是否有必要重新写一个?
static void idle_entry()
{
    iset(true);
    while (1) {
        yield();
    }
}

static void kmt_init()
{
    for (int i = 0; i < cpu_count(); i++) {
        // 初始化 idle 进程
        task_head[i] = (task_t *)pmm->alloc(sizeof(task_t));
        task_head[i]->list.next = task_head[i]->list.prev = NULL;
        task_head[i]->list.node_num = 0;
        task_head[i]->cpu_id = i;
        task_head[i]->canary = MAGIC;
        task_head[i]->status = TASK_RUNNABLE;
        task_head[i]->context = kcontext((Area){&task_head[i]->canary + 1, task_head[i] + 1}, idle_entry, NULL);
        currents[i] = task_head[i];
    }

    kmt->spin_init(&task_lock, "task_lock");
    os->on_irq(INT_MIN, EVENT_NULL, kmt_context_save);  // 总是最先调用
    os->on_irq(INT_MAX, EVENT_NULL, kmt_schedule);      // 总是最后调用
}

// 创建一个线程 (task_t 应当事先被分配好)，这个线程立即就可以被调度执行
// ? (但调用 create 时中断可能处于关闭状态，在打开中断后它才获得被调度执行的权利)
// 创建的线程永不返回——但它有可能在永远不会被调度执行的情况下被调用 kmt->teardown 回收
// ! 线程安全的：允许任意线程调用，不会在中断处理程序中调用
static int kmt_create(task_t *task, const char *name, void (*entry)(void *arg), void *arg)
{
    kmt->spin_lock(&task_lock);

    task->status = TASK_RUNNABLE;
    task->name = name;
    task->context = kcontext((Area){&task->canary + 1, task + 1}, entry, arg);
    task->cpu_id = cpu_current();
    task->canary = MAGIC;

    task->list.next = task->list.prev = NULL;
    task->list.node_num = 0;
    list_head *list = &current_head->list;
    current_head->list.node_num++;
    while (list->next != NULL) {
        list = list->next;
    }
    list->next = &task->list;
    task->list.prev = list;

    kmt->spin_unlock(&task_lock);

    if (DEBUG) printf("create task %s\n", task->name);

    return 0;
}

// teardown 相应回收为线程分配的资源
// 线程只有在永远不会被调度到处理器上执行的前提下才能被回收。
// 可以假设回收的时候线程不再持有任何自旋锁或在信号量上等待。
// ! 线程安全的：允许任意线程调用，不会在中断处理程序中调用
static void kmt_teardown(task_t *task)
{
    if (DEBUG) printf("task %s teardown\n", task->name);
    kmt->spin_lock(&task_lock);

    list_head *next = task->list.next;
    list_head *prev = task->list.prev;
    prev->next = next;
    if (next != NULL) next->prev = prev;
    pmm->free(task);
    task_head[task->cpu_id]->list.node_num--;

    kmt->spin_unlock(&task_lock);
}

// ! 线程/中断安全的
static void spin_init(spinlock_t *lk, const char *name)
{
    lk->name = name;
    lk->locked = 0;
    lk->interrupt = false;
    if (DEBUG) printf("lock %s initialized\n", lk->name);
}

// 会关闭处理器的中断，因此对一个处理器而言，持有任何一个自旋锁之后就不会再发生线程切换
// ! 线程/中断安全的
static void spin_lock(spinlock_t *lk)
{
    bool i = ienabled();
    iset(false);
    while (atomic_xchg(&lk->locked, 1)) {
        // yield();
        ;
    }
    lk->interrupt = i;
}

// 在解除最后一个当前处理器持有的自旋锁之后，需要将处理器的中断"状态恢复"
// ! 线程/中断安全的
static void spin_unlock(spinlock_t *lk)
{
    int i = lk->interrupt;
    atomic_xchg(&lk->locked, 0);
    if (i) iset(true);
}

// 初始时 value == 1 可以把信号量当互斥锁；
// 初始时 value == 0 可以把信号量作为生产者-消费者缓冲区管理实现
// ! 线程安全的
static void sem_init(sem_t *sem, const char *name, int value)
{
    sem->name = name;
    kmt->spin_init(&sem->lock, name);
    sem->value = value;
    for (int i = 0; i < MAX_SEM_TASK; i++) {
        sem->task_list[i] = NULL;
    }
    sem->task_num = 0;
    if (DEBUG) printf("sem %s initialized\n", sem->name);
}

// P 操作，count 减 1，如果计数器数值小于零则线程睡眠等待
// ! 线程安全的
static void sem_wait(sem_t *sem)
{
    assert(sem != NULL);
    if (DEBUG) printf("sem %s waiting, value = %d\n", sem->name, sem->value);

    kmt->spin_lock(&sem->lock);  // 获得自旋锁
    int flag = false;            // 标记是否 P 失效
    sem->value--;                // 自旋锁保证原子性
    if (sem->value < 0) {        // 没有资源，需要等待
        kmt->spin_lock(&task_lock);
        current->status = TASK_BLOCKED;  // 当前线程不能再执行
        sem->task_list[sem->task_num++] = current;
        flag = true;
        kmt->spin_unlock(&task_lock);
    }
    kmt->spin_unlock(&sem->lock);
    if (flag) {  // 如果 P 失败，不能继续执行
        // (注意此时可能有线程执行 V 操作)
        yield();  // 引发一次上下文切换
    }
}

// V 操作，count 加 1，同时如果有正在睡眠的线程，则把睡眠的线程唤醒
// ! 线程/中断安全的
static void sem_signal(sem_t *sem)
{
    assert(sem != NULL);
    if (DEBUG) printf("sem %s signal, value = %d\n", sem->name, sem->value);

    kmt->spin_lock(&sem->lock);
    sem->value++;
    if (sem->task_num > 0) {
        kmt->spin_lock(&task_lock);
        int task_id = rand() % sem->task_num;
        sem->task_list[task_id]->status = TASK_RUNNABLE;
        sem->task_list[task_id] = sem->task_list[--sem->task_num];
        sem->task_list[sem->task_num + 1] = NULL;
        kmt->spin_unlock(&task_lock);
    }
    kmt->spin_unlock(&sem->lock);
}

MODULE_DEF(kmt) = {
    .init = kmt_init,
    .create = kmt_create,
    .teardown = kmt_teardown,
    .spin_init = spin_init,
    .spin_lock = spin_lock,
    .spin_unlock = spin_unlock,
    .sem_init = sem_init,
    .sem_wait = sem_wait,
    .sem_signal = sem_signal,
};