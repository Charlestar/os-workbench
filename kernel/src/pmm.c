#include <common.h>

static uintptr_t page_header_start = 0, page_data_start = 0;
static size_t total_pages = 0;
static list_head *free_lists_head = NULL;
static list_head *free_lists_end = NULL;
static list_head *lists[MAX_CPU][SIZE_KIND];

/*---------------- lock part ---------------*/
static spinlock_t global_lock;
static spinlock_t lists_lock[MAX_CPU][SIZE_KIND];

static void pmm_spin_init(spinlock_t *lk)
{
    lk->name = "pmm";
    lk->locked = 0;
    lk->cpu_id = -1;
}

#ifndef TRIVIAL_PMM
static void pmm_spin_lock(spinlock_t *lk)
{
    while (atomic_xchg(&lk->locked, 1))
        ;
}

static void pmm_spin_unlock(spinlock_t *lk) { atomic_xchg(&lk->locked, 0); }

static void test_lock(void) {}
static void test_unlock(void) {}
#else
static void pmm_spin_lock(spinlock_t *lk) { (void)lk; }
static void pmm_spin_unlock(spinlock_t *lk) { (void)lk; }

static void test_lock(void)
{
    while (atomic_xchg(&global_lock.locked, 1))
        ;
}

static void test_unlock(void) { atomic_xchg(&global_lock.locked, 0); }
#endif

/*---------------- main part ---------------*/

static void page_init(page_t *page)
{
    pmm_spin_init(&page->lock);
    page->obj_cnt = 0;
    page->obj_size = 0;
    page->cpu_id = 0;
    page->thd_list.prev = page->thd_list.next = NULL;
    page->thd_list.node_num = 0;
    page->obj_list.prev = page->obj_list.next = NULL;
    page->obj_list.node_num = 1;
    for (int i = 0; i < 64; i++) {
        page->bitmap[i] = 0;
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
        page->bitmap[i] = 0;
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
    page->obj_size = obj_size;
    page->cpu_id = cpu_id;
}

static void free_pages(page_t *page)
{
    assert(global_lock.locked == 1);
    assert(page != NULL);
    assert(page->obj_list.prev == NULL);

    size_t count = (size_t)page->obj_list.node_num;
    assert(count >= 1);
    page_t *last_page = (page_t *)((uintptr_t)page + (count - 1) * HDR_SIZE);
    assert(last_page->obj_list.next == NULL);
    assert(last_page->obj_list.node_num == 1);

    if (free_lists_end == NULL) {
        assert(free_lists_head == NULL);
        free_lists_head = &page->obj_list;
        free_lists_end = &last_page->obj_list;
    } else {
        free_lists_end->next = &page->obj_list;
        page->obj_list.prev = free_lists_end;
        free_lists_end = &last_page->obj_list;
    }
}

// 在页面中寻找空的位置
static void *slab_alloc(page_t *page)
{
    assert(page != NULL);
    assert(page->lock.locked == 1);

    int obj_maxnum = PAGE_SIZE / page->obj_size;
    if (page->obj_cnt == obj_maxnum) {
        return NULL;
    }

    uint64_t msb_chkr = (uint64_t)1 << 63;
    int data_bias = 0;
    for (; data_bias < PAGE_SIZE; data_bias += page->obj_size) {
        int block_id = data_bias / 64;
        int block_bias = data_bias % 64;
        if (((page->bitmap[block_id] << block_bias) & msb_chkr) == 0) {
            page->bitmap[block_id] |= (msb_chkr >> block_bias);
            page->obj_cnt += 1;
            return (void *)(page->data_ptr + (uintptr_t)data_bias);
        }
    }

    assert(0);
    return NULL;
}

// 直接按页面数进行分配，遍历所有空闲连续页段以找到满足对齐和长度要求的块
static page_t *global_alloc(size_t size)
{
    assert(global_lock.locked == 1);

    size_t needed_page_num = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    if (needed_page_num == 0) needed_page_num = 1;

    size_t align_standard = PAGE_SIZE;
    while (align_standard < size) align_standard <<= 1;

    list_head *run = free_lists_head;
    while (run != NULL) {
        page_t *run_page = CONTAINING_RECORD(run, page_t, obj_list);
        uintptr_t pos_ptr = align(run_page->data_ptr, align_standard);
        size_t jumped = (pos_ptr - run_page->data_ptr) / PAGE_SIZE;
        size_t run_len = (size_t)run->node_num;

        if (run_len >= jumped + needed_page_num) {
            page_t *start_page = (page_t *)((uintptr_t)run_page + jumped * HDR_SIZE);
            page_t *end_page = (page_t *)((uintptr_t)start_page + (needed_page_num - 1) * HDR_SIZE);

            list_head *start_node = &start_page->obj_list;
            list_head *end_node = &end_page->obj_list;
            list_head *before = start_node->prev;
            list_head *after = end_node->next;

            if (before != NULL) {
                before->next = after;
            } else {
                free_lists_head = after;
            }
            if (after != NULL) {
                after->prev = before;
            } else {
                free_lists_end = before;
            }

            if (jumped > 0) {
                list_head *cur = run;
                for (size_t i = jumped; i > 0; i--) {
                    cur->node_num = (int)i;
                    cur = cur->next;
                }
                assert(cur == after);
            }

            start_node->prev = NULL;
            end_node->next = NULL;
            list_head *cur = start_node;
            for (size_t i = needed_page_num; i > 0; i--) {
                cur->node_num = (int)i;
                cur = cur->next;
            }
            assert(cur == NULL);

            return start_page;
        }

        page_t *last_in_run = (page_t *)((uintptr_t)run_page + (run_len - 1) * HDR_SIZE);
        run = last_in_run->obj_list.next;
    }

    if (DEBUG_PMM) printf("No enough aligned pages for size %zu.\n", size);
    return NULL;
}

// aligned to 2^i, where 2^i >= size
static void *kalloc(size_t size)
{
    if (DEBUG_PMM) printf("kalloc size: %zu ...\t", size);
    if (size > 16 MB) {
        return NULL;
    }
    if (size == 0) {
        size = 1;
    }

    test_lock();
    void *pos = NULL;
    int cpu_id = cpu_current();
    assert(cpu_id >= 0 && cpu_id < MAX_CPU);

    if (size > PAGE_SIZE) {
        if (DEBUG_PMM) printf("large allocation");
        pmm_spin_lock(&global_lock);
        page_t *page_group = global_alloc(size);
        if (page_group != NULL) {
            int alloc_sz = (int)(((size + PAGE_SIZE - 1) / PAGE_SIZE) * PAGE_SIZE);
            page_assign(page_group, alloc_sz, cpu_id);
            pos = (void *)page_group->data_ptr;
        }
        pmm_spin_unlock(&global_lock);
    } else {
        if (DEBUG_PMM) printf("slab allocation");
        int log_size = 0;
        while (((size_t)1 << log_size) < size) log_size += 1;
        assert(log_size < SIZE_KIND);
        int obj_size = 1 << log_size;

        pmm_spin_lock(&lists_lock[cpu_id][log_size]);
        list_head *thd_list = lists[cpu_id][log_size];
        while (pos == NULL && thd_list != NULL) {
            page_t *page = CONTAINING_RECORD(thd_list, page_t, thd_list);
            pmm_spin_lock(&page->lock);
            pos = slab_alloc(page);
            pmm_spin_unlock(&page->lock);
            thd_list = thd_list->next;
        }
        if (pos == NULL) {
            pmm_spin_lock(&global_lock);
            page_t *new_page = global_alloc(PAGE_SIZE);
            pmm_spin_unlock(&global_lock);

            if (new_page != NULL) {
                pmm_spin_lock(&new_page->lock);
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
                pmm_spin_unlock(&new_page->lock);
            }
        }
        pmm_spin_unlock(&lists_lock[cpu_id][log_size]);
    }

    if (DEBUG_PMM && pos != NULL) printf(" at %p\n", pos);
    test_unlock();
    return pos;
}

// 回收页面内空间
static void slab_free(page_t *page, uintptr_t ptr)
{
    assert(page->lock.locked == 1);
    assert(ptr >= page->data_ptr && ptr < page->data_ptr + PAGE_SIZE);

    int data_bias = (int)(ptr - page->data_ptr);
    assert(page->obj_size > 0 && (data_bias % page->obj_size) == 0);

    int block_id = data_bias / 64;
    int block_bias = data_bias % 64;
    uint64_t msb_chkr = (uint64_t)1 << 63;

    assert(((page->bitmap[block_id] << block_bias) & msb_chkr) != 0);

    page->bitmap[block_id] ^= (msb_chkr >> block_bias);
    page->obj_cnt -= 1;
}

static void kfree(void *ptr)
{
    if (ptr == NULL) return;
    test_lock();
    if (DEBUG_PMM) printf("freeing address: %p\n", ptr);

    uintptr_t ptr_addr = (uintptr_t)ptr;
    assert(ptr_addr >= page_data_start);
    size_t page_idx = (ptr_addr - page_data_start) / PAGE_SIZE;
    assert(page_idx < total_pages);

    page_t *page = (page_t *)(page_header_start + page_idx * HDR_SIZE);
    if (page->obj_size > PAGE_SIZE) {
        assert((ptr_addr - page_data_start) % PAGE_SIZE == 0);
        pmm_spin_lock(&global_lock);
        assert(page->obj_list.node_num > 1);
        page->obj_size = 0;
        free_pages(page);
        pmm_spin_unlock(&global_lock);
    } else {
        pmm_spin_lock(&page->lock);
        slab_free(page, ptr_addr);
        pmm_spin_unlock(&page->lock);
    }
    test_unlock();
}

// 框架代码中的 pmm_init (在 AbstractMachine 中运行)
static void pmm_init(void)
{
    assert(sizeof(page_t) <= HDR_SIZE);
    uintptr_t pmsize = (uintptr_t)heap.end - (uintptr_t)heap.start;
    if (DEBUG_PMM) printf("Got %zu MiB heap: [%p, %p)\n", (size_t)(pmsize >> 20), heap.start, heap.end);

    pmm_spin_init(&global_lock);
    for (int i = 0; i < MAX_CPU; i++) {
        for (int j = 0; j < SIZE_KIND; j++) {
            lists[i][j] = NULL;
            pmm_spin_init(&lists_lock[i][j]);
        }
    }

    size_t page_nums = pmsize / (PAGE_SIZE + HDR_SIZE);
    page_header_start = align((uintptr_t)heap.start, HDR_SIZE);
    page_data_start = align(page_header_start + HDR_SIZE * page_nums, PAGE_SIZE);
    while (page_nums > 0 && page_data_start + page_nums * PAGE_SIZE > (uintptr_t)heap.end) {
        page_nums--;
        page_data_start = align(page_header_start + HDR_SIZE * page_nums, PAGE_SIZE);
    }
    assert(page_nums > 0);
    total_pages = page_nums;

    uintptr_t page_header_addr = page_header_start;
    uintptr_t page_data_addr = page_data_start;
    page_t *pre_page = divide_heap(page_header_addr, page_data_addr);
    pre_page->obj_list.node_num = (int)page_nums;

    for (size_t i = page_nums - 1; i > 0; i--) {
        page_header_addr += HDR_SIZE;
        page_data_addr += PAGE_SIZE;
        page_t *page = divide_heap(page_header_addr, page_data_addr);
        page->obj_list.node_num = (int)i;
        pre_page->obj_list.next = &page->obj_list;
        page->obj_list.prev = &pre_page->obj_list;

        pre_page = page;
    }
    free_lists_head = &(((page_t *)page_header_start)->obj_list);
    free_lists_end = &pre_page->obj_list;

    if (DEBUG_PMM) printf("pmm initialization complete (%zu pages)\n", total_pages);
}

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
