#include <common.h>

#define current currents[cpu_current()]
#define last lasts[cpu_current()]
#define idle idles[cpu_current()]

#define chk_canary(value) assert(MAGIC == (uint32_t)(value))

static spinlock_t task_lock;
static int ncli[MAX_CPU];
static bool intena[MAX_CPU];

task_t *currents[MAX_CPU];
task_t *lasts[MAX_CPU];
task_t *idles[MAX_CPU];
static list_head *task_head = NULL;
static list_head *task_tail = NULL;
static int task_num = 0;

static void pushcli(void)
{
    bool old = ienabled();
    iset(false);
    int c = cpu_current();
    assert(c >= 0 && c < MAX_CPU);
    if (ncli[c] == 0) {
        intena[c] = old;
    }
    ncli[c]++;
}

static void popcli(void)
{
    int c = cpu_current();
    assert(c >= 0 && c < MAX_CPU);
    assert(!ienabled());
    assert(ncli[c] > 0);
    ncli[c]--;
    if (ncli[c] == 0 && intena[c]) {
        iset(true);
    }
}

static bool holding(const spinlock_t *lk)
{
    return lk->locked != 0 && lk->cpu_id == cpu_current();
}

static void add_task(task_t *task)
{
    assert(task_tail->next == NULL);
    task_tail->next = &task->list;
    task->list.prev = task_tail;
    task_tail = &task->list;
    task_tail->next = NULL;
}

static void del_task(task_t *task)
{
    list_head *next = task->list.next;
    list_head *prev = task->list.prev;
    assert(prev != NULL);
    prev->next = next;

    if (next != NULL) {
        next->prev = prev;
    } else {
        assert(task_tail == &task->list);
        task_tail = prev;
    }
    task->list.next = task->list.prev = NULL;
}

// 寄存器现场保存
static Context *kmt_context_save(Event ev, Context *context)
{
    (void)ev;
    kmt->spin_lock(&task_lock);

    if (last) {
        add_task(last);
        last = NULL;
    }
    current->context = context;
    if (current->status == TASK_RUNNING) current->status = TASK_SLEEPING;
    if (current != idle) last = current;
    chk_canary(current->canary);
    kmt->spin_unlock(&task_lock);
    return NULL;
}

// 执行调度程序
static Context *kmt_schedule(Event ev, Context *context)
{
    (void)ev;
    (void)context;
    kmt->spin_lock(&task_lock);

    list_head *list = task_head->next;
    while (list) {
        task_t *task = CONTAINING_RECORD(list, task_t, list);
        if (task->status == TASK_SLEEPING) {
            assert(current->status != TASK_RUNNING);
            current = task;
            current->status = TASK_RUNNING;
            break;
        }
        list = list->next;
    }

    if (list == NULL) current = idle;
    if (current != idle) del_task(current);

    assert(current != NULL);
    chk_canary(current->canary);
    if (DEBUG_KMT) printf("task %s scheduled to cpu %d\n", current->name, cpu_current());

    kmt->spin_unlock(&task_lock);
    return current->context;
}

static void idle_entry(void *arg)
{
    (void)arg;
    iset(true);
    while (1) {
        yield();
    }
}

static void kmt_init(void)
{
    assert(cpu_count() <= MAX_CPU);

    task_head = (list_head *)pmm->alloc(sizeof(list_head));
    assert(task_head != NULL);
    task_head->next = task_head->prev = NULL;
    task_head->node_num = 0;
    task_tail = task_head;

    for (int i = 0; i < MAX_CPU; i++) {
        ncli[i] = 0;
        intena[i] = false;
        currents[i] = NULL;
        lasts[i] = NULL;
        idles[i] = NULL;
    }

    for (int i = 0; i < cpu_count(); i++) {
        idles[i] = (task_t *)pmm->alloc(sizeof(task_t));
        assert(idles[i] != NULL);
        memset(idles[i], 0, sizeof(task_t));
        idles[i]->name = "idle";
        idles[i]->pid = -1;
        idles[i]->cpu_id = i;
        idles[i]->canary = MAGIC;
        idles[i]->status = TASK_RUNNING;
        idles[i]->context = kcontext((Area){&idles[i]->canary + 1, idles[i] + 1}, idle_entry, NULL);
        currents[i] = idles[i];
    }

    kmt->spin_init(&task_lock, "task_lock");
    os->on_irq(INT_MIN, EVENT_NULL, kmt_context_save);  // 总是最先调用
    os->on_irq(INT_MAX, EVENT_NULL, kmt_schedule);      // 总是最后调用
    srand((unsigned int)io_read(AM_TIMER_UPTIME).us);
}

static int kmt_create(task_t *task, const char *name, void (*entry)(void *arg), void *arg)
{
    assert(task != NULL);

    kmt->spin_lock(&task_lock);
    memset(task, 0, sizeof(task_t));
    task->status = TASK_SLEEPING;
    task->name = name ? name : "unnamed";
    task->context = kcontext((Area){&task->canary + 1, task + 1}, entry, arg);
    task->cpu_id = cpu_current();
    task->canary = MAGIC;
    task->list.next = task->list.prev = NULL;
    task->pid = task_num++;
    if (current == NULL || current == idle) {
        task->path_inode = 0;
    } else {
        task->path_inode = current->path_inode;
    }

    add_task(task);

    if (DEBUG_KMT) printf("create task %s\n", task->name);

    int pid = task->pid;
    kmt->spin_unlock(&task_lock);
    return pid;
}

static void kmt_teardown(task_t *task)
{
    if (task == NULL) return;
    if (DEBUG_KMT) printf("task %s teardown\n", task->name);

    kmt->spin_lock(&task_lock);

    for (int i = 0; i < MAX_CPU; i++) {
        if (lasts[i] == task) {
            lasts[i] = NULL;
        }
    }
    if (task->list.prev != NULL) {
        del_task(task);
    }
    pmm->free(task);

    kmt->spin_unlock(&task_lock);
}

static void spin_init(spinlock_t *lk, const char *name)
{
    lk->name = name;
    lk->locked = 0;
    lk->cpu_id = -1;
    if (DEBUG_KMT) printf("lock %s initialized\n", lk->name);
}

static void spin_lock(spinlock_t *lk)
{
    pushcli();
    panic_on(holding(lk), "re-acquiring held spinlock");
    while (atomic_xchg(&lk->locked, 1))
        ;
    __sync_synchronize();
    lk->cpu_id = cpu_current();
}

static void spin_unlock(spinlock_t *lk)
{
    panic_on(!holding(lk), "releasing unheld spinlock");
    lk->cpu_id = -1;
    __sync_synchronize();
    atomic_xchg(&lk->locked, 0);
    popcli();
}

static void sem_init(sem_t *sem, const char *name, int value)
{
    sem->name = name;
    kmt->spin_init(&sem->lock, name);
    sem->value = value;
    for (int i = 0; i < MAX_SEM_TASK; i++) {
        sem->task_list[i] = NULL;
    }
    sem->task_num = 0;
    if (DEBUG_KMT) printf("sem %s initialized\n", sem->name);
}

static void sem_wait(sem_t *sem)
{
    assert(sem != NULL);

    kmt->spin_lock(&sem->lock);
    bool blocked = false;
    sem->value--;
    if (sem->value < 0) {
        kmt->spin_lock(&task_lock);
        current->status = TASK_BLOCKED;
        kmt->spin_unlock(&task_lock);

        panic_on(sem->task_num >= MAX_SEM_TASK, "semaphore wait queue overflow");
        sem->task_list[sem->task_num++] = current;
        blocked = true;
    }
    kmt->spin_unlock(&sem->lock);
    if (blocked) {
        yield();
    }
}

static void sem_signal(sem_t *sem)
{
    assert(sem != NULL);

    kmt->spin_lock(&sem->lock);
    sem->value++;
    if (sem->task_num > 0) {
        int task_id = rand() % sem->task_num;
        task_t *woken = sem->task_list[task_id];

        sem->task_list[task_id] = sem->task_list[--sem->task_num];
        sem->task_list[sem->task_num] = NULL;

        kmt->spin_lock(&task_lock);
        woken->status = TASK_SLEEPING;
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
