#include <common.h>

// /*---------------- lock part ---------------*/
// spinlock_t global_lock = {0};

// static void spin_init(spinlock_t *lk) { lk->locked = 0; }

// static void spin_lock(spinlock_t *lk)
// {
//     while (atomic_xchg(&lk->locked, 1))
//         ;
// }

// static void spin_unlock(spinlock_t *lk) { atomic_xchg(&lk->locked, 0); }

// /*---------------- main part ---------------*/

// list_head *lists[MAX_CPU][SIZE_KIND];
// uintptr_t heap_ptr = 0;

// static void page_init(page_t *page, int obj_size, int cpu_id)
// {
//     assert(page != NULL);
//     memset(page, 0, PAGE_SIZE);

//     spin_init(&page->lock);
//     page->obj_cnt = 0;
//     page->obj_size = obj_size;
//     page->cpu_id = cpu_id;
//     page->data_ptr = (void *)((uintptr_t)page + 4 KB);
// }

// // fast/slow paths
// // 在页面中寻找空的位置
// static void *slab_alloc(page_t *page)
// {
//     assert(page != NULL);

//     int obj_maxnum = 4 KB / page->obj_size;
//     if (page->obj_cnt == obj_maxnum) return NULL;
//     uint64_t msb_chkr = (uint64_t)1 << 63;

//     spin_lock(&page->lock);
//     int data_bias = 0;
//     for (; data_bias < 4 KB; data_bias += page->obj_size) {
//         int block_id = data_bias / 64;
//         uint64_t block = page->bitmap[block_id];
//         int block_bias = data_bias % 64;
//         if (((block << block_bias) & msb_chkr) == (uint64_t)0) {
//             page->bitmap[block_id] |= (msb_chkr >> block_bias);
//             page->obj_cnt += 1;
//             break;
//         } else {
//             continue;
//         }
//     }

//     assert(data_bias + page->obj_size <= 4 KB);
//     spin_unlock(&page->lock);
//     return (void *)((uintptr_t)page->data_ptr + data_bias);
// }

// void *global_alloc(size_t size)
// {
//     spin_lock(&global_lock);
//     void *pos = NULL;
//     size_t align_standard = 0x1;
//     while (align_standard < size) align_standard <<= 1;
//     // 如果分配页面，这里是按照页面头对齐的，数据段依旧没有对齐
//     // 简单的通过申请每页面8K，让数据从中间开始
//     uintptr_t pos_ptr = align(heap_ptr, align_standard);
//     if (DEBUG) printf("aligned pos ptr: %d\n", pos_ptr);
//     if (pos_ptr - heap_ptr >= 8 KB) {
//         // TODO: 我认为应该把这部分空间组织成页面利用起来
//     }
//     if (pos_ptr + size < (uintptr_t)heap.end) {
//         pos = (void *)pos_ptr;
//         heap_ptr = pos_ptr + size;
//     } else {
//         if (DEBUG) printf("There is no enough space left\n");
//     }
//     spin_unlock(&global_lock);
//     return pos;
// }

// // aligned to 2^i, where 2^i >= size
// // if possible, should initialize the memory allocated
// static void *kalloc(size_t size)
// {
//     if (DEBUG) printf("kalloc size: %d\n", size);
//     // if (size > 16 MB) {
//     //     return NULL;
//     // }
//     void *pos = NULL;
//     if (size > 4 KB) {
//         if (DEBUG) printf("large allocation\n");
//         pos = global_alloc(size);
//     } else {
//         if (DEBUG) printf("slab allocation\n");
//         int log_size = 1;
//         while ((1 << log_size) < size) log_size += 1;
//         assert(log_size <= 12);
//         int obj_size = (1 << log_size);
//         int cpu_id = cpu_current();
//         list_head *list = lists[cpu_id][log_size];

//         if (list == NULL) {
//             page_t *new_page = (page_t *)global_alloc(PAGE_SIZE);
//             page_init(new_page, obj_size, cpu_id);
//             lists[cpu_id][log_size] = &new_page->list;
//             pos = slab_alloc(new_page);
//         } else {
//             page_t *page = CONTAINING_RECORD(list, page_t, list);  // 前一个list是局部变量，后一个是结构体中的域名
//             pos = slab_alloc(page);
//             while (pos == NULL && list->next != NULL) {
//                 list = list->next;
//                 page_t *page = CONTAINING_RECORD(list, page_t, list);
//                 pos = slab_alloc(page);
//             }
//             if (pos == NULL) {
//                 page_t *new_page = (page_t *)global_alloc(PAGE_SIZE);
//                 page_init(new_page, obj_size, cpu_id);
//                 list->next = &new_page->list;
//                 new_page->list.prev = list;
//                 pos = slab_alloc(new_page);
//             }
//         }
//     }
//     return pos;
// }

// ! test for .bss size!
static void *kalloc(size_t size) { return NULL; }

static void kfree(void *ptr) {}

static void pmm_init()
{
    // if (DEBUG) {
    //     uintptr_t pmsize = ((uintptr_t)heap.end - (uintptr_t)heap.start);
    //     printf("Got %d MiB heap: [%p, %p)\n", pmsize >> 20, heap.start, heap.end);
    // }
    // spin_init(&global_lock);
    // heap_ptr = (uintptr_t)heap.start;
    // for (int i = 0; i < MAX_CPU; i++) {
    //     for (int j = 0; j < SIZE_KIND; j++) {
    //         lists[i][j] = NULL;
    //     }
    // }
}

MODULE_DEF(pmm) = {
    .init = pmm_init,
    .alloc = kalloc,
    .free = kfree,
};
