#include <common.h>

uintptr_t page_header_start = 0, page_data_start = 0;
// TODO freelist 最好实现成两个维度，这样就能在free大内存后重新分配
list_head *free_lists_head = NULL;
list_head *free_lists_end = NULL;
list_head *lists[MAX_CPU][SIZE_KIND];
int now_page_id = 0;

/*---------------- lock part ---------------*/
spinlock_t global_lock;
spinlock_t lists_lock[MAX_CPU][SIZE_KIND];

static void spin_init(spinlock_t *lk) { lk->locked = 0; }
#ifndef TRIVIAL_PMM
static void spin_lock(spinlock_t *lk)
{
    while (atomic_xchg(&lk->locked, 1))
        ;
}

static void spin_unlock(spinlock_t *lk) { atomic_xchg(&lk->locked, 0); }

static void test_lock() {}
static void test_unlock() {}

#else

static void spin_lock(spinlock_t *lk) {}
static void spin_unlock(spinlock_t *lk) {}

static void test_lock()
{
    while (atomic_xchg(&global_lock.locked, 1))
        ;
}

static void test_unlock() { atomic_xchg(&global_lock.locked, 0); }
#endif

/*---------------- main part ---------------*/

static void page_init(page_t *page)
{
    spin_init(&page->lock);
    page->obj_cnt = 0;
    page->obj_size = 0;
    page->cpu_id = 0;
    page->thd_list.prev = page->thd_list.next = NULL;
    page->obj_list.prev = page->obj_list.next = NULL;
    page->obj_list.node_num = 1;
    for (int i = 0; i < 64; i++) {
        page->bitmap[i] = (uint64_t)0;
    }
}

static void page_reinit(page_t *page)
{
    assert(page->lock.locked == 1);
    page->obj_cnt = 0;
    page->obj_size = 0;
    page->cpu_id = 0;
    page->thd_list.prev = page->thd_list.next = NULL;
    for (int i = 0; i < 64; i++) {
        page->bitmap[i] = (uint64_t)0;
    }
}

static page_t *divide_heap(uintptr_t page_header_addr, uintptr_t page_data_addr)
{
    page_t *page = (page_t *)page_header_addr;
    page->data_ptr = page_data_addr;
    page_init(page);
    return page;
}

static void page_assign(page_t *page, int obj_size, int cpu_id)
{
    assert(page != NULL);
    // assert(page->lock.locked == 1);

    page->obj_size = obj_size;
    page->cpu_id = cpu_id;
}

static void free_pages(page_t *page)
{
    // 必须在持有锁的时候进行操作
    assert(global_lock.locked == 1);

    if (free_lists_end == NULL) {
        assert(free_lists_head == NULL);
        free_lists_head = free_lists_end = &page->obj_list;
    } else {
        free_lists_end->next = &page->obj_list;
        page->obj_list.prev = free_lists_end;
        free_lists_end = &page->obj_list;
    }
    // 在 free 前要确保是断开的一段链
    while (free_lists_end->next != NULL) {
        free_lists_end = free_lists_end->next;
    }
    assert(free_lists_end->node_num == 1);
}

// fast/slow paths
// 在页面中寻找空的位置
static void *slab_alloc(page_t *page)
{
    assert(page != NULL);
    // assert(page->lock.locked == 1);
    void *pos = NULL;

    int obj_maxnum = PAGE_SIZE / page->obj_size;
    if (page->obj_cnt == obj_maxnum)
        pos = NULL;
    else {
        uint64_t msb_chkr = (uint64_t)1 << 63;

        int data_bias = 0;
        for (; data_bias < PAGE_SIZE; data_bias += page->obj_size) {
            int block_id = data_bias / 64;
            int block_bias = data_bias % 64;
            if (((page->bitmap[block_id] << block_bias) & msb_chkr) == (uint64_t)0) {
                page->bitmap[block_id] |= (msb_chkr >> block_bias);
                page->obj_cnt += 1;
                break;
            }
        }
        assert(data_bias + page->obj_size <= PAGE_SIZE);
        pos = (void *)(page->data_ptr + data_bias);
    }

    return pos;
}

// 直接按页面数进行分配，返回一个页面块
page_t *global_alloc(size_t size)
{
    assert(global_lock.locked == 1);
    page_t *page = NULL;
    int needed_page_num = (size + PAGE_SIZE - 1) / PAGE_SIZE;

    list_head *now_list = free_lists_head;
    if (now_list == NULL) {
        if (DEBUG_PMM) printf("No empty page left.\n");
        return NULL;
    }
    size_t align_standard = 0x1;
    while (align_standard < size) align_standard <<= 1;
    page_t *now_page = CONTAINING_RECORD(now_list, page_t, obj_list);

    uintptr_t pos_ptr = align(now_page->data_ptr, align_standard);
    int jumped_page_num = (pos_ptr - now_page->data_ptr) / PAGE_SIZE;

    if (now_list->node_num < needed_page_num + jumped_page_num) {
        if (DEBUG_PMM) printf("No enough pages.\n");
        return NULL;
    }

    page_t *start_page = (page_t *)((uintptr_t)now_page + jumped_page_num * HDR_SIZE);

    page = start_page;

    for (int i = 0; i < needed_page_num + jumped_page_num; i++) {
        free_lists_head = free_lists_head->next;
    }

    if (free_lists_head == NULL) {
        free_lists_end = NULL;
    }

    list_head *start_page_list = &start_page->obj_list;
    if (jumped_page_num != 0) {
        for (int i = jumped_page_num; i > 0; i--) {
            now_list->node_num = i;
            now_list = now_list->next;
        }
        start_page_list->prev->next = NULL;
        start_page_list->prev = NULL;
        free_pages(now_page);
    }
    assert(now_list == start_page_list);

    for (int i = needed_page_num; i > 0; i--) {
        start_page_list->node_num = i;
        start_page_list = start_page_list->next;
    }
    assert(start_page_list == free_lists_head);

    if (start_page_list != NULL) {
        start_page_list->prev->next = NULL;
        start_page_list->prev = NULL;
    }

    return page;
}

// aligned to 2^i, where 2^i >= size
// if possible, should initialize the memory allocated
static void *kalloc(size_t size)
{
    if (DEBUG_PMM) printf("kalloc size: %d ...\t", size);
    if (size > 16 MB) {
        return NULL;
    }
    test_lock();
    void *pos = NULL;
    int cpu_id = cpu_current();
    if (size > 4 KB) {
        if (DEBUG_PMM) printf("large allocation");
        spin_lock(&global_lock);
        page_t *page_group = global_alloc(size);
        if (page_group == NULL) {
            pos = NULL;
        } else {
            page_assign(page_group, ((size + PAGE_SIZE - 1) / PAGE_SIZE) * PAGE_SIZE, cpu_id);
            pos = (void *)page_group->data_ptr;
        }
        spin_unlock(&global_lock);
    } else {
        if (DEBUG_PMM) printf("slab allocation");
        int log_size = 0;
        while ((1 << log_size) < size) log_size += 1;
        assert(log_size <= 12);
        int obj_size = (1 << log_size);

        spin_lock(&lists_lock[cpu_id][log_size]);
        list_head *thd_list = lists[cpu_id][log_size];
        while (pos == NULL && thd_list != NULL) {
            page_t *page = CONTAINING_RECORD(thd_list, page_t, thd_list);
            spin_lock(&page->lock);
            pos = slab_alloc(page);
            spin_unlock(&page->lock);
            thd_list = thd_list->next;
        }
        if (pos == NULL) {
            spin_lock(&global_lock);
            page_t *new_page = (page_t *)global_alloc(PAGE_SIZE);
            spin_unlock(&global_lock);

            if (new_page == NULL) {
                pos = NULL;
            } else {
                spin_lock(&new_page->lock);
                page_reinit(new_page);
                page_assign(new_page, obj_size, cpu_id);
                if (lists[cpu_id][log_size] == NULL) {
                    lists[cpu_id][log_size] = &new_page->thd_list;
                } else {
                    new_page->thd_list.next = lists[cpu_id][log_size];
                    lists[cpu_id][log_size]->prev = &new_page->thd_list;
                    lists[cpu_id][log_size] = &new_page->thd_list;
                }
                pos = slab_alloc(new_page);
                spin_unlock(&new_page->lock);
            }
        }
        spin_unlock(&lists_lock[cpu_id][log_size]);
    }
    if (DEBUG_PMM && pos != NULL) printf(" at %p\n", pos);
    test_unlock();
    return pos;
}

// 回收页面和大地址空间
static void global_free(page_t *page)
{
    assert(global_lock.locked == 1);

    if (DEBUG_PMM) printf("freeing pages ...");
    int log_size = 1;
    while ((page->obj_size >> log_size) != 0) log_size++;
    log_size--;
    if (page->thd_list.prev != NULL) {
        page->thd_list.prev->next = page->thd_list.next;
    } else {
        if (log_size <= 12) {
            spin_lock(&lists_lock[page->cpu_id][log_size]);
            lists[page->cpu_id][log_size] = page->thd_list.next;
            spin_unlock(&lists_lock[page->cpu_id][log_size]);
        }
    }
    if (page->thd_list.next != NULL) {
        page->thd_list.next->prev = page->thd_list.prev;
    }

    free_pages(page);
    if (DEBUG_PMM) printf(" success\n");
}

// 回收页面内空间
static void slab_free(page_t *page, uintptr_t ptr)
{
    // assert(page->lock.locked == 1);

    int data_bias = ptr - (uintptr_t)page->data_ptr;
    int block_id = data_bias / 64;
    int block_bias = data_bias % 64;
    uint64_t msb_chkr = (uint64_t)1 << 63;

    assert(((page->bitmap[block_id] << block_bias) & msb_chkr) != (uint64_t)0);

    page->bitmap[block_id] ^= (msb_chkr >> block_bias);
    page->obj_cnt -= 1;
}

static void kfree(void *ptr)
{
    if (ptr == NULL) return;
    test_lock();
    if (DEBUG_PMM) printf("freeing address: %p\n", (uintptr_t)ptr);
    uintptr_t ptr_addr = (uintptr_t)ptr;
    page_t *page = (page_t *)(page_header_start + ((ptr_addr - page_data_start) / PAGE_SIZE) * HDR_SIZE);
    spin_lock(&page->lock);
    if (page->obj_list.next != NULL) {
        spin_lock(&global_lock);
        assert(page->obj_list.node_num > 1);
        global_free(page);
        spin_unlock(&global_lock);
    } else {
        slab_free(page, ptr_addr);
        // if (page->obj_cnt == 0) {
        //     spin_lock(&global_lock);
        //     global_free(page);
        //     spin_unlock(&global_lock);
        // }
    }
    spin_unlock(&page->lock);
    test_unlock();
}

// 框架代码中的 pmm_init (在 AbstractMachine 中运行)
static void pmm_init()
{
    uintptr_t pmsize = ((uintptr_t)heap.end - (uintptr_t)heap.start);
    if (DEBUG_PMM) printf("Got %d MiB heap: [%p, %p)\n", pmsize >> 20, heap.start, heap.end);

    spin_init(&global_lock);
    for (int i = 0; i < MAX_CPU; i++) {
        for (int j = 0; j < SIZE_KIND; j++) {
            lists[i][j] = NULL;
            spin_init(&lists_lock[i][j]);
        }
    }

    // 将所有堆区初始化为页面
    int page_nums = (pmsize / (PAGE_SIZE + HDR_SIZE)) - 1;
    page_header_start = align((uintptr_t)heap.start, HDR_SIZE);
    page_data_start = align(page_header_start + HDR_SIZE * page_nums, PAGE_SIZE);

    uintptr_t page_header_addr = page_header_start;
    uintptr_t page_data_addr = page_data_start;
    page_t *pre_page = divide_heap(page_header_addr, page_data_addr);
    pre_page->obj_list.node_num = page_nums;

    for (int i = page_nums - 1; i > 0; i--) {
        page_header_addr += HDR_SIZE;
        page_data_addr += PAGE_SIZE;
        page_t *page = divide_heap(page_header_addr, page_data_addr);
        page->obj_list.node_num = i;
        pre_page->obj_list.next = &page->obj_list;
        page->obj_list.prev = &pre_page->obj_list;

        pre_page = page;
    }
    free_lists_head = &(((page_t *)page_header_start)->obj_list);
    free_lists_end = &pre_page->obj_list;

    if (DEBUG_PMM) printf("pmm initialization complete\n");
}

// L2 新增
static void *kalloc_safe(size_t size)
{
    bool i = ienabled();
    iset(false);
    void *ret = kalloc(size);
    if (i) iset(true);
    return ret;
}

static void kfree_safe(void *ptr)
{
    bool i = ienabled();
    iset(false);
    kfree(ptr);
    if (i) iset(true);
}

MODULE_DEF(pmm) = {
    .init = pmm_init,
    .alloc = kalloc_safe,
    .free = kfree_safe,
};
