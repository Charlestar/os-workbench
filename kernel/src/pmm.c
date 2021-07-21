#include <common.h>

/*---------------- lock part ---------------*/
spinlock_t global_lock;

static void spin_init(spinlock_t *lk) { lk->locked = 0; }

static void spin_lock(spinlock_t *lk)
{
    while (atomic_xchg(&lk->locked, 1))
        ;
}

static void spin_unlock(spinlock_t *lk) { atomic_xchg(&lk->locked, 0); }

/*---------------- main part ---------------*/

list_head *lists[MAX_CPU][SIZE_KIND];
list_head *free_lists = NULL;
uintptr_t heap_ptr = 0;

static void page_init(page_t *page, int obj_size, int cpu_id)
{
    assert(page != NULL);

    spin_init(&page->lock);
    page->obj_cnt = 0;
    page->obj_size = obj_size;
    page->cpu_id = cpu_id;
    page->data_ptr = (void *)((uintptr_t)page + HDR_SIZE);
    page->list.prev = NULL;
    page->list.next = NULL;
    for (int i = 0; i < 64; i++) {
        page->bitmap[i] = (uint64_t)0;
    }
}

static void add_free(page_t *page)
{
    assert(page != NULL);
    assert(global_lock.locked == 1);
    if (free_lists == NULL) {
        free_lists = &page->list;
    } else {
        page->list.next = free_lists;
        free_lists->prev = &page->list;
        free_lists = &page->list;
    }
}

// fast/slow paths
// 在页面中寻找空的位置
static void *slab_alloc(page_t *page)
{
    assert(page != NULL);

    int obj_maxnum = 4 KB / page->obj_size;
    if (page->obj_cnt == obj_maxnum) return NULL;
    uint64_t msb_chkr = (uint64_t)1 << 63;

    int data_bias = 0;
    for (; data_bias < 4 KB; data_bias += page->obj_size) {
        int block_id = data_bias / 64;
        int block_bias = data_bias % 64;
        int flag = false;
        spin_lock(&page->lock);
        if (((page->bitmap[block_id] << block_bias) & msb_chkr) == (uint64_t)0) {
            page->bitmap[block_id] |= (msb_chkr >> block_bias);
            page->obj_cnt += 1;
            flag = true;
        }
        spin_unlock(&page->lock);
        if (flag) {
            break;
        }
    }

    assert(data_bias + page->obj_size <= 4 KB);
    return (void *)((uintptr_t)page->data_ptr + data_bias);
}

static void *global_alloc(size_t size)
{
    void *pos = NULL;
    size_t align_standard = 0x1;
    while (align_standard < size) align_standard <<= 1;
    // 如果分配页面，这里是按照页面头对齐的，数据段依旧没有对齐
    // 简单的通过申请每页面8K，让数据从中间开始
    spin_lock(&global_lock);
    uintptr_t pos_ptr = align(heap_ptr, align_standard);
    if (DEBUG) printf("aligned pos ptr: %x\n", pos_ptr);
    heap_ptr = align(heap_ptr, PAGE_SIZE);
    while (pos_ptr - heap_ptr >= PAGE_SIZE) {
        page_t *page = (page_t *)heap_ptr;
        add_free(page);
        heap_ptr += PAGE_SIZE;
    }
    if (pos_ptr + size < (uintptr_t)heap.end) {
        pos = (void *)pos_ptr;
        heap_ptr = pos_ptr + size;
    } else {
        if (DEBUG) printf("There is no enough space left\n");
    }
    spin_unlock(&global_lock);
    return pos;
}

static page_t *page_assign()
{
    if (DEBUG) printf("assigning a page\n");
    page_t *page = NULL;
    spin_lock(&global_lock);
    if (free_lists != NULL) {
        page = CONTAINING_RECORD(free_lists, page_t, list);
        free_lists = free_lists->next;
        free_lists->prev = NULL;
    }
    spin_unlock(&global_lock);
    if (page == NULL) page = (page_t *)global_alloc(PAGE_SIZE);
    assert(page != NULL);
    return page;
}

// aligned to 2^i, where 2^i >= size
// if possible, should initialize the memory allocated
static void *kalloc(size_t size)
{
    // if (DEBUG) printf("kalloc size: %d\n", size);
    if (size > 16 MB) {
        return NULL;
    }
    void *pos = NULL;
    if (size > 4 KB) {
        // if (DEBUG) printf("large allocation\n");
        pos = global_alloc(size);
    } else {
        // if (DEBUG) printf("slab allocation\n");
        int log_size = 1;
        while ((1 << log_size) < size) log_size += 1;
        assert(log_size <= 12);
        int obj_size = (1 << log_size);
        int cpu_id = cpu_current();
        list_head *list = lists[cpu_id][log_size];

        if (list == NULL) {
            // page_t *new_page = (page_t *)global_alloc(PAGE_SIZE);
            page_t *new_page = page_assign();
            page_init(new_page, obj_size, cpu_id);
            lists[cpu_id][log_size] = &new_page->list;
            pos = slab_alloc(new_page);
        } else {
            page_t *page = CONTAINING_RECORD(list, page_t, list);  // 前一个list是局部变量，后一个是结构体中的域名
            pos = slab_alloc(page);
            while (pos == NULL && list->next != NULL) {
                list = list->next;
                page_t *page = CONTAINING_RECORD(list, page_t, list);
                pos = slab_alloc(page);
            }
            if (pos == NULL) {
                // page_t *new_page = (page_t *)global_alloc(PAGE_SIZE);
                page_t *new_page = page_assign();
                page_init(new_page, obj_size, cpu_id);
                list->next = &new_page->list;
                new_page->list.prev = list;
                pos = slab_alloc(new_page);
            }
        }
    }
    if (DEBUG) printf("alloc address: %x\n", (uintptr_t)pos);
    return pos;
}

// 回收页面和大地址空间
// static void global_free(uintptr_t ptr) {}
// 简化成只回收页面
static void global_free(page_t *page)
{
    if (DEBUG) printf("freeing a page\n");
    spin_lock(&global_lock);
    int log_size = 0;
    while ((page->obj_size >> log_size) != 0) log_size++;
    log_size--;
    if (page->list.prev != NULL) {
        page->list.prev->next = page->list.next;
    } else {
        lists[page->cpu_id][log_size] = page->list.next;
    }
    if (page->list.next != NULL) {
        page->list.next->prev = page->list.prev;
    }

    if (free_lists == NULL) {
        free_lists = &page->list;
    } else {
        page->list.next = free_lists;
        free_lists->prev = &page->list;
        free_lists = &page->list;
    }
    spin_unlock(&global_lock);
    if (DEBUG) printf("freed a page\n");
}

// 回收页面内空间
static void slab_free(page_t *page, uintptr_t ptr)
{
    int data_bias = ptr - (uintptr_t)page->data_ptr;
    int block_id = data_bias / 64;
    int block_bias = data_bias % 64;
    uint64_t msb_chkr = (uint64_t)1 << 63;

    assert(((page->bitmap[block_id] << block_bias) & msb_chkr) != (uint64_t)0);
    spin_lock(&page->lock);

    page->bitmap[block_id] ^= (msb_chkr >> block_bias);
    page->obj_cnt -= 1;

    if (page->obj_cnt == 0) global_free(page);

    spin_unlock(&page->lock);
    // TODO 在锁外释放页面，是否会产生bug？
}

static void kfree(void *ptr)
{
    if (DEBUG) printf("freeing address: %p", (uintptr_t)ptr);
    uintptr_t ptr_addr = (uintptr_t)ptr;
    page_t *page = (page_t *)(((ptr_addr - HDR_SIZE) / PAGE_SIZE) * PAGE_SIZE);
    int cpu_id = cpu_current();
    int obj_size = page->obj_size;
    int log_size = 0;
    while ((obj_size >> log_size) != 0) log_size++;
    log_size--;
    if (log_size < 0 || log_size > 12) {
        // global_free(ptr_addr);
        return;
    }

    list_head *list = lists[cpu_id][log_size];
    while (list != NULL) {
        if (page == CONTAINING_RECORD(list, page_t, list)) {
            slab_free(page, ptr_addr);
            if (DEBUG) printf(" done\n");
            return;
        } else {
            list = list->next;
        }
    }
    // global_free(ptr_addr);
}

// 框架代码中的 pmm_init (在 AbstractMachine 中运行)
static void pmm_init()
{
    if (DEBUG) {
        uintptr_t pmsize = ((uintptr_t)heap.end - (uintptr_t)heap.start);
        printf("Got %d MiB heap: [%p, %p)\n", pmsize >> 20, heap.start, heap.end);
    }
    spin_init(&global_lock);
    heap_ptr = (uintptr_t)heap.start;
    for (int i = 0; i < MAX_CPU; i++) {
        for (int j = 0; j < SIZE_KIND; j++) {
            lists[i][j] = NULL;
        }
    }
}

MODULE_DEF(pmm) = {
    .init = pmm_init,
    .alloc = kalloc,
    .free = kfree,
};
