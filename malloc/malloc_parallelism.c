//

/* BCST - 计算机系统导论
 * 修改为带线程安全的并行内存分配器
 * 使用MSVC兼容的原子操作
 */

/* BCST - 计算机系统导论
 * 作者:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * 此项目（代码仓库和视频）归yangminz独家所有
 * 未经yangminz许可，不得用于商业和盈利目的
 * 
 * 修改为带线程安全的并行内存分配器
 * 修复内联汇编错误
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <signal.h>
#include "../headers/allocator.h"

void os_syscall_brk(void);
int heap_init(void);

/* ------------------------------------- */
/*  自旋锁实现（GCC/Clang内联汇编版）   */
/* ------------------------------------- */

// 自旋锁类型定义
typedef volatile uint32_t spinlock_t;

// 初始化自旋锁
static inline void spinlock_init(spinlock_t *lock) {
    *lock = 0;
}

#if defined(__GNUC__) || defined(__clang__)
// GCC/Clang 使用内联汇编

static inline void spinlock_lock(spinlock_t *lock) {
    uint32_t old_val;
    __asm__ volatile(
        "1:                     \n\t"
        "movl $0, %%eax         \n\t"
        "movl $1, %%edx         \n\t"
        "lock; cmpxchg %1, %%edx\n\t"
        "jz 2f                  \n\t"
        "pause                  \n\t"
        "jmp 1b                 \n\t"
        "2:                     \n\t"
        : "=a" (old_val), "+m" (*lock)
        :
        : "edx", "memory", "cc"
    );
}

static inline void spinlock_unlock(spinlock_t *lock) {
    __asm__ volatile(
        "sfence             \n\t"
        "movl $0, %0        \n\t"
        : "=m" (*lock)
        :
        : "memory"
    );
}

#else
// 非GCC编译器使用伪代码占位（仅供IntelliSense检查）

static inline void spinlock_lock(spinlock_t *lock) {
    while (*lock || __sync_val_compare_and_swap(lock, 0, 1)) {
        // 自旋等待
    }
}

static inline void spinlock_unlock(spinlock_t *lock) {
    *lock = 0;
}

#endif

// 全局堆锁 - 保护整个堆和分配器数据结构
static spinlock_t heap_lock;  // C11原子变量会自动初始化为0

/* ------------------------------------- */
/*  操作系统实现                        */
/* ------------------------------------- */

// 系统调用brk的模拟
void os_syscall_brk(void)
{
    // 空函数，模拟系统调用
}

// 扩展堆空间
uint32_t extend_heap(uint32_t size)
{
    // 向上取整到页对齐（4096字节）
    size = (uint32_t)round_up((uint64_t)size, 4096);
    if (heap_end_vaddr - heap_start_vaddr + size <= HEAP_MAX_SIZE)
    {
        // 调用brk系统调用请求堆页
        os_syscall_brk();
        heap_end_vaddr += size;
    }
    else
    {
        return 0;  // 无法扩展堆
    }

    // 设置新的边界标记块
    uint64_t epilogue = get_epilogue();
    set_allocated(epilogue, ALLOCATED);
    set_blocksize(epilogue, 0);

    return size;  // 返回实际扩展的大小
}

/* ------------------------------------- */
/*  空闲块管理实现                      */
/* ------------------------------------- */

/* 根据编译选项选择不同的空闲块管理实现 */
#ifdef IMPLICIT_FREE_LIST
int implicit_list_initialize_free_block();
uint64_t implicit_list_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize);
int implicit_list_insert_free_block(uint64_t free_header);
int implicit_list_delete_free_block(uint64_t free_header);
void implicit_list_check_free_block();
#endif

#ifdef EXPLICIT_FREE_LIST
int explicit_list_initialize_free_block();
uint64_t explicit_list_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize);
int explicit_list_insert_free_block(uint64_t free_header);
int explicit_list_delete_free_block(uint64_t free_header);
void explicit_list_check_free_block();
#endif

#ifdef REDBLACK_TREE
int redblack_tree_initialize_free_block();
uint64_t redblack_tree_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize);
int redblack_tree_insert_free_block(uint64_t free_header);
int redblack_tree_delete_free_block(uint64_t free_header);
void redblack_tree_check_free_block();
#endif

// 初始化空闲块管理数据结构
static int initialize_free_block(void)
{
#ifdef IMPLICIT_FREE_LIST
    return implicit_list_initialize_free_block();
#endif

#ifdef EXPLICIT_FREE_LIST
    return explicit_list_initialize_free_block();
#endif

#ifdef REDBLACK_TREE
    return redblack_tree_initialize_free_block();
#endif

    return 0;
}

// 搜索合适大小的空闲块
static uint64_t search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize)
{
#ifdef IMPLICIT_FREE_LIST
    return implicit_list_search_free_block(payload_size, alloc_blocksize);
#endif

#ifdef EXPLICIT_FREE_LIST
    return explicit_list_search_free_block(payload_size, alloc_blocksize);
#endif

#ifdef REDBLACK_TREE
    return redblack_tree_search_free_block(payload_size, alloc_blocksize);
#endif

    if (alloc_blocksize != NULL)
    {
        *alloc_blocksize = (uint32_t)(round_up(payload_size, 8) + 8);
    }
    return NIL;
}

// 插入空闲块到管理结构
static int insert_free_block(uint64_t free_header)
{
#ifdef IMPLICIT_FREE_LIST
    return implicit_list_insert_free_block(free_header);
#endif

#ifdef EXPLICIT_FREE_LIST
    return explicit_list_insert_free_block(free_header);
#endif

#ifdef REDBLACK_TREE
    return redblack_tree_insert_free_block(free_header);
#endif

    (void)free_header;
    return 0;
}

// 从管理结构中删除空闲块
static int delete_free_block(uint64_t free_header)
{
#ifdef IMPLICIT_FREE_LIST
    return implicit_list_delete_free_block(free_header);
#endif

#ifdef EXPLICIT_FREE_LIST
    return explicit_list_delete_free_block(free_header);
#endif

#ifdef REDBLACK_TREE
    return redblack_tree_delete_free_block(free_header);
#endif

    (void)free_header;
    return 0;
}

// 检查空闲块管理结构的正确性
static void check_free_block(void)
{
#ifdef IMPLICIT_FREE_LIST
    implicit_list_check_free_block();
#endif

#ifdef EXPLICIT_FREE_LIST
    explicit_list_check_free_block();
#endif

#ifdef REDBLACK_TREE
    redblack_tree_check_free_block();
#endif
}

/* ------------------------------------- */
/*  Malloc和Free实现                     */
/* ------------------------------------- */
static void check_heap_correctness_locked(void);
void check_heap_correctness(void);

// 合并相邻的空闲块
static uint64_t merge_blocks_as_free(uint64_t low, uint64_t high)
{
    // 验证输入参数
    assert(low % 8 == 4);
    assert(high % 8 == 4);
    assert(get_firstblock() <= low && low < get_lastblock());
    assert(get_firstblock() < high && high <= get_lastblock());
    assert(get_nextheader(low) == high);
    assert(get_prevheader(high) == low);

    // 计算合并后的块大小
    uint32_t blocksize = get_blocksize(low) + get_blocksize(high);

    // 设置合并后的块信息
    set_blocksize(low, blocksize);
    set_allocated(low, FREE);

    // 设置合并后的块脚注
    uint64_t footer = get_footer(low);
    set_blocksize(footer, blocksize);
    set_allocated(footer, FREE);

    return low;  // 返回合并后的块头地址
}

// 尝试通过分割块来分配内存
static uint64_t try_alloc_with_splitting(uint64_t block_vaddr, uint32_t request_blocksize)
{
    if (request_blocksize < 8)
    {
        return NIL;  // 请求大小太小
    }

    uint64_t b = block_vaddr;

    uint32_t b_blocksize = get_blocksize(b);
    uint32_t b_allocated = get_allocated(b);

    // 检查块是否空闲且足够大
    if (b_allocated == FREE && b_blocksize >= request_blocksize)
    {
        // 先获取left_footer（delete_free_block可能修改块内容）
        uint64_t left_footer = get_footer(b);

        // 从空闲块管理结构中删除此块
        delete_free_block(b);

        // 设置分配块的头信息
        set_allocated(b, ALLOCATED);
        set_blocksize(b, request_blocksize);

        // 设置分配块的脚注信息
        uint64_t b_footer = b + request_blocksize - 4;
        set_allocated(b_footer, ALLOCATED);
        set_blocksize(b_footer, request_blocksize);

        // 检查是否需要分割剩余空间
        uint32_t left_size = b_blocksize - request_blocksize;
        if (left_size >= 8)
        {
            // 分割块：创建新的空闲块
            uint64_t left_header = get_nextheader(b);
            set_allocated(left_header, FREE);
            set_blocksize(left_header, b_blocksize - request_blocksize);

            set_allocated(left_footer, FREE);
            set_blocksize(left_footer, b_blocksize - request_blocksize);

            assert(get_footer(left_header) == left_footer);
            insert_free_block(left_header);  // 将剩余部分插入空闲块管理结构
        }
        return get_payload(b);  // 返回有效载荷地址
    }

    return NIL;  // 分配失败
}

// 尝试扩展堆来分配内存
static uint64_t try_extend_heap_to_alloc(uint32_t size)
{
    // 获取最后一个块的地址
    uint64_t old_last = get_lastblock();

    uint32_t last_allocated = get_allocated(old_last);
    uint32_t last_blocksize = get_blocksize(old_last);

    // 计算需要从操作系统请求的大小
    uint32_t to_request_from_OS = size;
    if (last_allocated == FREE)
    {
        // 最后一个块是空闲的，可以合并使用
        to_request_from_OS -= last_blocksize;
        delete_free_block(old_last);
    }

    uint64_t old_epilogue = get_epilogue();

    // 扩展堆
    uint32_t os_allocated_size = extend_heap(to_request_from_OS);
    if (os_allocated_size != 0)
    {
        assert(os_allocated_size >= 4096);
        assert(os_allocated_size % 4096 == 0);

        uint64_t payload_header = NIL;

        // 根据最后一个块的状态处理
        if (last_allocated == ALLOCATED)
        {
            // 不需要合并：使用旧的边界标记作为新的最后块
            uint64_t new_last = old_epilogue;
            set_allocated(new_last, FREE);
            set_blocksize(new_last, os_allocated_size);

            // 设置新的脚注
            uint64_t new_last_footer = get_footer(new_last);
            set_allocated(new_last_footer, FREE);
            set_blocksize(new_last_footer, os_allocated_size);
            insert_free_block(new_last);

            payload_header = new_last;
        }
        else
        {
            // 需要与最后一个块合并
            set_allocated(old_last, FREE);
            set_blocksize(old_last, last_blocksize + os_allocated_size);

            uint64_t last_footer = get_footer(old_last);
            set_allocated(last_footer, FREE);
            set_blocksize(last_footer, last_blocksize + os_allocated_size);

            // 重新插入空闲块管理结构
            insert_free_block(old_last);

            payload_header = old_last;
        }

        // 尝试分配
        uint64_t payload_vaddr = try_alloc_with_splitting(payload_header, size);

        if (payload_vaddr != NIL)
        {
#ifdef DEBUG_MALLOC
            check_heap_correctness_locked();
#endif
            return payload_vaddr;  // 分配成功
        }
    }

    // 如果分配失败，恢复原来的空闲块
    if (last_allocated == FREE)
    {
        insert_free_block(old_last);
    }

    // 无法从操作系统分配页面
#ifdef DEBUG_MALLOC
    check_heap_correctness_locked();
    printf("操作系统无法为堆分配物理页面！\n");
#endif

    return NIL;  // 分配失败
}

// 初始化堆
int heap_init(void)
{
    // 注意：C11原子变量不需要显式初始化，但为清晰起见保留注释
    // spinlock_init(&heap_lock);  // 不再需要，atomic_uint32_t自动初始化

    // 获取锁（虽然初始化通常只在单线程中调用）
    spinlock_lock(&heap_lock);

    // 将所有堆内存清零（按8字节为单位）
    for (int i = 0; i < HEAP_MAX_SIZE / 8; i++)
    {
        *(uint64_t *)&heap[i * 8] = 0;
    }

    // 设置堆的起始和结束地址
    heap_start_vaddr = 0;
    heap_end_vaddr = 4096;

    // 设置序言块（固定大小的已分配块）
    uint64_t prologue_header = get_prologue();
    set_allocated(prologue_header, ALLOCATED);
    set_blocksize(prologue_header, 8);

    uint64_t prologue_footer = prologue_header + 4;
    set_allocated(prologue_footer, ALLOCATED);
    set_blocksize(prologue_footer, 8);

    // 设置边界标记块（只有脚注的块）
    uint64_t epilogue = get_epilogue();
    set_allocated(epilogue, ALLOCATED);
    set_blocksize(epilogue, 0);

    // 设置第一个常规块（初始时是空闲的）
    uint64_t first_header = get_firstblock();
    set_allocated(first_header, FREE);
    set_blocksize(first_header, 4096 - 4 - 8 - 4);

    uint64_t first_footer = get_footer(first_header);
    set_allocated(first_footer, FREE);
    set_blocksize(first_footer, 4096 - 4 - 8 - 4);

    // 初始化空闲块管理结构
    initialize_free_block();

    // 释放锁
    spinlock_unlock(&heap_lock);

    return 1;  // 初始化成功
}

// 内存分配函数（线程安全）
uint64_t mem_alloc(uint32_t size)
{
    // 验证请求大小
    assert(0 < size && size < HEAP_MAX_SIZE - 4 - 8 - 4);

    // 获取全局锁
    spinlock_lock(&heap_lock);

    uint32_t alloc_blocksize = 0;
    uint64_t payload_header = search_free_block(size, &alloc_blocksize);
    uint64_t payload_vaddr = NIL;

    // 尝试从空闲块中分配
    if (payload_header != NIL)
    {
        payload_vaddr = try_alloc_with_splitting(payload_header, alloc_blocksize);
        assert(payload_vaddr != NIL);
    }
    else
    {
        // 尝试扩展堆来分配
        payload_vaddr = try_extend_heap_to_alloc(alloc_blocksize);
    }

    // 如果没有分配到内存，返回NULL
    if (payload_vaddr == NIL)
    {
        spinlock_unlock(&heap_lock);
        return (uint64_t)0;  // 返回NULL
    }

    // 8字节对齐检查
    assert((payload_vaddr & 0x7) == 0x0);

#ifdef DEBUG_MALLOC
    check_heap_correctness_locked();
    check_free_block();
#endif

    // 释放锁
    spinlock_unlock(&heap_lock);

    return payload_vaddr;  // 返回分配的内存地址
}

// 内存释放函数（线程安全）
void mem_free(uint64_t payload_vaddr)
{
    if (payload_vaddr == NIL || payload_vaddr == 0)
    {
        return;  // 空指针，直接返回
    }

    // 获取全局锁
    spinlock_lock(&heap_lock);

    // 验证参数有效性
    assert(get_firstblock() < payload_vaddr && payload_vaddr < get_epilogue());
    assert((payload_vaddr & 0x7) == 0x0);

    // 获取块头地址
    uint64_t req = get_header(payload_vaddr);
    uint64_t req_footer = get_footer(req); // 对于最后一个块，可能是0

    // 验证块状态
    uint32_t req_allocated = get_allocated(req);
    assert(req_allocated == ALLOCATED); // 避免重复释放

    // 获取相邻块信息
    uint64_t next = get_nextheader(req);
    uint64_t prev = get_prevheader(req);

    uint32_t next_allocated = get_allocated(next);
    uint32_t prev_allocated = get_allocated(prev);

    // 根据相邻块的状态处理四种情况
    if (next_allocated == ALLOCATED && prev_allocated == ALLOCATED)
    {
        // 情况1：两边都是已分配块
        // *A(A->F)A* ==> *AFA*
        set_allocated(req, FREE);
        set_allocated(req_footer, FREE);

        insert_free_block(req);  // 插入空闲块管理结构
#ifdef DEBUG_MALLOC
        check_heap_correctness_locked();
        check_free_block();
#endif
    }
    else if (next_allocated == FREE && prev_allocated == ALLOCATED)
    {
        // 情况2：右边是空闲块，左边是已分配块
        // *A(A->F)FA ==> *AFFA ==> *A[FF]A 合并当前块和右边块
        delete_free_block(next);

        uint64_t one_free  = merge_blocks_as_free(req, next);

        insert_free_block(one_free);
#ifdef DEBUG_MALLOC
        check_heap_correctness_locked();
        check_free_block();
#endif
    }
    else if (next_allocated == ALLOCATED && prev_allocated == FREE)
    {
        // 情况3：左边是空闲块，右边是已分配块
        // AF(A->F)A* ==> AFFA* ==> A[FF]A* 合并当前块和左边块
        delete_free_block(prev);

        uint64_t one_free  = merge_blocks_as_free(prev, req);

        insert_free_block(one_free);
#ifdef DEBUG_MALLOC
        check_heap_correctness_locked();
        check_free_block();
#endif
    }
    else if (next_allocated == FREE && prev_allocated == FREE)
    {
        // 情况4：两边都是空闲块
        // AF(A->F)FA ==> AFFFA ==> A[FFF]A 合并三个块
        delete_free_block(prev);
        delete_free_block(next);

        uint64_t one_free = merge_blocks_as_free(merge_blocks_as_free(prev, req), next);

        insert_free_block(one_free);
#ifdef DEBUG_MALLOC
        check_heap_correctness_locked();
        check_free_block();
#endif
    }
    else
    {
        // 异常情况：不应该发生，因为四个状态已经覆盖所有可能
        // 如果到达这里，说明程序状态已经损坏
#ifdef DEBUG_MALLOC
        printf("释放内存时发生异常：相邻块状态非法\n");
#endif
        // 解锁后终止程序（避免死锁）
        spinlock_unlock(&heap_lock);
        exit(1);
    }

    // 释放锁
    spinlock_unlock(&heap_lock);
}

/* ------------------------------------- */
/*  调试和正确性检查                    */
/* ------------------------------------- */

// 在调用者已持有heap_lock时检查堆
static void check_heap_correctness_locked(void)
{
    int linear_free_counter = 0;
    uint64_t p = get_firstblock();
    while(p != NIL && p <= get_lastblock())
    {
        assert(p % 8 == 4);
        assert(get_firstblock() <= p && p <= get_lastblock());

        uint64_t f = get_footer(p);
        uint32_t blocksize = get_blocksize(p);
        if (blocksize != 8)
        {
            // 验证头脚注一致性
            assert(get_blocksize(p) == get_blocksize(f));
            assert(get_allocated(p) == get_allocated(f));
        }

        // 规则：相邻的空闲块总是被合并在一起
        // 最小化外部碎片
        if (get_allocated(p) == FREE)
        {
            linear_free_counter += 1;
        }
        else
        {
            linear_free_counter = 0;
        }
        assert(linear_free_counter <= 1);  // 不能有连续的空闲块

        p = get_nextheader(p);
    }
}

// 对外调试接口：内部自行加锁
void check_heap_correctness(void)
{
    spinlock_lock(&heap_lock);
    check_heap_correctness_locked();
    spinlock_unlock(&heap_lock);
}

// 打印块信息
static void block_info_print(uint64_t h)
{
    uint32_t a = get_allocated(h);
    uint32_t s = get_blocksize(h);
    uint64_t f = get_footer(h);

    uint32_t hv = *(uint32_t *)&heap[h];
    uint32_t fv = *(uint32_t *)&heap[f];

    // 提取块标志位
    uint32_t p8 = (hv >> 1) & 0x1;
    uint32_t b8 = (hv >> 2) & 0x1;
    uint32_t rb = (fv >> 1) & 0x1;

    printf("头地址:%llu,\t脚注地址:%llu,\t大小:%u,\t(分配状态:%u,RB:%u,B8:%u,P8:%u)\n",
        (unsigned long long)h, (unsigned long long)f, s, a, rb, b8, p8);
}

// 打印堆中所有块的信息
static void heap_blocks_print(void)
{
    // 打印时也需要获取锁
    spinlock_lock(&heap_lock);

    printf("============\n堆块信息:\n");
    uint64_t h = get_firstblock();
    int i = 0;
    while (i < (HEAP_MAX_SIZE / 8) && h != NIL && h < get_epilogue())
    {
        block_info_print(h);
        h = get_nextheader(h);
    }
    printf("============\n");

    spinlock_unlock(&heap_lock);
}

/* ------------------------------------- */
/*  添加的辅助函数                      */
/* ------------------------------------- */

// 清空分配的内存（可选，根据需求）
// 注意：此函数内部会获取heap_lock，调用者不得已持有该锁，否则会导致死锁
static void mem_clear(uint64_t addr, uint32_t size) {
    // 参数有效性检查
    if (addr == 0 || addr == NIL || size == 0) {
        return;
    }

    // 边界检查：确保addr在有效范围内
    if (addr >= HEAP_MAX_SIZE) {
        return;
    }

    // 获取锁
    spinlock_lock(&heap_lock);

    // addr是heap内偏移，不是宿主进程地址
    uint64_t max_len = HEAP_MAX_SIZE - addr;
    uint64_t clear_len = (size <= max_len) ? size : max_len;
    for (uint64_t i = 0; i < clear_len; ++i) {
        heap[addr + i] = 0;
    }

    spinlock_unlock(&heap_lock);
}
