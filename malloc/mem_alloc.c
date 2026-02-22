/* BCST - Introduction to Computer Systems
 * Author:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * This project (code repository and videos) is exclusively owned by yangminz 
 * and shall not be used for commercial and profitting purpose 
 * without yangminz's permission.
 */

//os_syscall_brk(): 模拟系统调用（实际应调用brk）;extend_heap(): 扩展堆大小，进行页对齐
// mem_alloc(): 分配内存，搜索空闲块或扩展堆
// mem_free(): 释放内存，处理四种合并情况
// merge_blocks_as_free(): 合并相邻空闲块


#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <signal.h>
#include "../headers/allocator.h"

/* ------------------------------------- */
/*  操作系统接口实现                     */
/* ------------------------------------- */

// 空的系统调用函数（实际应调用brk系统调用）
void os_syscall_brk()
{
    // 空函数
}

// 扩展堆大小 :纯扩展：只向OS申请内存
uint32_t extend_heap(uint32_t size)
{
    // 页对齐（4KB）
    size = (uint32_t)round_up((uint64_t)size, 4096);
    if (heap_end_vaddr - heap_start_vaddr + size <= HEAP_MAX_SIZE) //heap_start_vaddr: 堆起始地址
    {
        // 调用brk系统调用申请内存
        os_syscall_brk();
        heap_end_vaddr += size; // 将堆结束地址向后移动size字节
    }
    else
    {
        return 0;
    }

    // 设置新扩展区域的结束标记
    uint64_t epilogue = get_epilogue(); // 获取扩展区域的结束标记位置
    set_allocated(epilogue, ALLOCATED); // 设置该内存块为已分配状态
    set_blocksize(epilogue, 0);   // 设置块大小为0

    return size;
}

/* ------------------------------------- */
/*  空闲块管理实现                       */
/* ------------------------------------- */

// 三种空闲块数据结构的前置声明
#ifdef IMPLICIT_FREE_LIST
// 隐式空闲列表
int implicit_list_initialize_free_block();
uint64_t implicit_list_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize);
int implicit_list_insert_free_block(uint64_t free_header);
int implicit_list_delete_free_block(uint64_t free_header);
void implicit_list_check_free_block();
#endif

#ifdef EXPLICIT_FREE_LIST
// 显式空闲列表
int explicit_list_initialize_free_block();
uint64_t explicit_list_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize);
int explicit_list_insert_free_block(uint64_t free_header);
int explicit_list_delete_free_block(uint64_t free_header);
void explicit_list_check_free_block();
#endif

#ifdef REDBLACK_TREE
// 红黑树
int redblack_tree_initialize_free_block();
uint64_t redblack_tree_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize);
int redblack_tree_insert_free_block(uint64_t free_header);
int redblack_tree_delete_free_block(uint64_t free_header);
void redblack_tree_check_free_block();
#endif

// 根据配置选择不同的空闲块初始化
static int initialize_free_block()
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
}

// 搜索空闲块（根据配置调用不同实现）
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
}

// 插入空闲块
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
}

// 删除空闲块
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
}

// 检查空闲块（调试用）
static void check_free_block()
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
/*  Malloc 和 Free 实现                  */
/* ------------------------------------- */

// 堆正确性检查函数声明
void check_heap_correctness();

// 合并两个相邻的空闲块
static uint64_t merge_blocks_as_free(uint64_t low, uint64_t high)
{
    assert(low % 8 == 4);
    assert(high % 8 == 4);
    assert(get_firstblock() <= low && low < get_lastblock());
    assert(get_firstblock() < high && high <= get_lastblock());
    assert(get_nextheader(low) == high);
    assert(get_prevheader(high) == low);

    // 计算合并后的总大小
    uint32_t blocksize = get_blocksize(low) + get_blocksize(high);

    // 设置合并块的头部和尾部
    set_blocksize(low, blocksize);
    set_allocated(low, FREE);

    uint64_t footer = get_footer(low);
    set_blocksize(footer, blocksize);
    set_allocated(footer, FREE);

    return low;
}

// 尝试分割分配块
static uint64_t try_alloc_with_splitting(uint64_t block_vaddr, uint32_t request_blocksize)
{
    if (request_blocksize < 8) return NIL;

    uint64_t b = block_vaddr;
    uint32_t b_blocksize = get_blocksize(b);   // 获取当前块大小（含头部和尾部）
    uint32_t b_allocated = get_allocated(b);   // 获取当前块分配状态（0=空闲）

    if (b_allocated == FREE && b_blocksize >= request_blocksize)  // 1 检查块是否空闲且大小足够
    {
        // 从空闲列表中删除该块
        delete_free_block(b);

        // 分配请求的块
        set_allocated(b, ALLOCATED);        // 标记为已分配
        set_blocksize(b, request_blocksize); // 设置块大小为请求大小

        // 设置尾部 位于块末尾前4字节
        uint64_t b_footer = b + request_blocksize - 4;
        set_allocated(b_footer, ALLOCATED);
        set_blocksize(b_footer, request_blocksize);

        //2 如果剩余空间足够大，则分割出新的空闲块
        uint32_t left_size = b_blocksize - request_blocksize;  // 计算分割后的剩余空间
        if (left_size >= 8)
        {
            uint64_t left_header = get_nextheader(b);// 新空闲块头部位置（原块 + 请求大小）
            set_allocated(left_header, FREE);         //标记新块空闲
            set_blocksize(left_header, left_size);     // 设置新块大小

            set_allocated(get_footer(left_header), FREE);
            set_blocksize(get_footer(left_header), left_size);

            insert_free_block(left_header);
        }
        return get_payload(b);      //通常为 b + 4（跳过头部）
    }

    return NIL;
}

// 尝试扩展堆来满足分配请求
static uint64_t try_extend_heap_to_alloc(uint32_t size)
{
    uint64_t old_last = get_lastblock();
    uint32_t last_allocated = get_allocated(old_last);
    uint32_t last_blocksize = get_blocksize(old_last);

    // 计算需要从OS申请的大小
    uint32_t to_request_from_OS = size;
    if (last_allocated == FREE)
    {
        to_request_from_OS -= last_blocksize;
        delete_free_block(old_last);
    }

    // 扩展堆
    uint32_t os_allocated_size = extend_heap(to_request_from_OS);
    if (os_allocated_size != 0)
    {
        uint64_t payload_header = NIL;

        if (last_allocated == ALLOCATED)
        {
            // 原最后块已分配，新扩展的块作为新的空闲块
            uint64_t new_last = get_epilogue();
            set_allocated(new_last, FREE);
            set_blocksize(new_last, os_allocated_size);
            set_allocated(get_footer(new_last), FREE);
            set_blocksize(get_footer(new_last), os_allocated_size);
            insert_free_block(new_last);
            payload_header = new_last;
        }
        else
        {
            // 原最后块空闲，合并后重新插入
            set_blocksize(old_last, last_blocksize + os_allocated_size);
            set_blocksize(get_footer(old_last), last_blocksize + os_allocated_size);
            insert_free_block(old_last);
            payload_header = old_last;
        }

        // 尝试分配
        uint64_t payload_vaddr = try_alloc_with_splitting(payload_header, size);
        if (payload_vaddr != NIL) return payload_vaddr;
    }

    // 恢复原状态
    if (last_allocated == FREE) insert_free_block(old_last);
    return NIL;
}

// 堆初始化
int heap_init()
{
    // 清零
    for (int i = 0; i < HEAP_MAX_SIZE / 8; i += 8)
    {
        *(uint64_t *)&heap[i] = 0;
    }

    // 设置堆边界
    heap_start_vaddr = 0;
    heap_end_vaddr = 4096;

    // 设置序言块
    uint64_t prologue_header = get_prologue();  // 获取序言块头部地址（如0
    set_allocated(prologue_header, ALLOCATED);   // 标记为已分配
    set_blocksize(prologue_header, 8);          // 大小8字节（含头部+尾部）
    set_allocated(prologue_header + 4, ALLOCATED);
    set_blocksize(prologue_header + 4, 8);

    // 设置结束标记
    uint64_t epilogue = get_epilogue();
    set_allocated(epilogue, ALLOCATED);
    set_blocksize(epilogue, 0);  // 大小0（特殊标记）

    // 设置第一个空闲块
    uint64_t first_header = get_firstblock();   // 获取首个块地址（如8）
    set_allocated(first_header, FREE);           // 标记空闲
    set_blocksize(first_header, 4096 - 4 - 8 - 4);     // 大小=总空间-边界开销
    uint64_t first_footer = get_footer(first_header);  // 计算尾部地址
    set_allocated(first_footer, FREE);
    set_blocksize(first_footer, 4096 - 4 - 8 - 4);

    // 初始化空闲块数据结构
    initialize_free_block();

    return 1;
}

// 内存分配
uint64_t mem_alloc(uint32_t size)
{
    assert(0 < size && size < HEAP_MAX_SIZE - 4 - 8 - 4);//（大于0且小于最大可用堆空间）

    uint32_t alloc_blocksize = 0;   // 存储计算后的实际分配块大小（含元数据）
    uint64_t payload_header = search_free_block(size, &alloc_blocksize);//三种数据结构的搜索
    uint64_t payload_vaddr = NIL;   // 初始化返回地址为无效值

    if (payload_header != NIL) 
    {
        // 找到合适的空闲块，尝试分配
        payload_vaddr = try_alloc_with_splitting(payload_header, alloc_blocksize);
        assert(payload_vaddr != NIL);// 分配失败则报错
    }
    else
    {
        // 情况2：无合适空闲块，扩展堆空间后再分配
        payload_vaddr = try_extend_heap_to_alloc(alloc_blocksize);
    }

    return payload_vaddr;  // 返回分配内存的虚拟地址
}

// 内存释放
void mem_free(uint64_t payload_vaddr)
{
    if (payload_vaddr == NIL) return;

    assert(get_firstblock() < payload_vaddr && payload_vaddr < get_epilogue());// 有效载荷地址在堆的范围内（介于第一个块和结尾之间）
    assert((payload_vaddr & 0x7) == 0x0); // 断言：确保地址是8字节对齐的（低3位为0）

    uint64_t req = get_header(payload_vaddr);
    uint64_t req_footer = get_footer(req);
    uint32_t req_allocated = get_allocated(req);
    uint32_t req_blocksize = get_blocksize(req);

    assert(req_allocated == ALLOCATED); // 不能重复释放

    // 获取相邻块信息
    uint64_t next = get_nextheader(req);
    uint64_t prev = get_prevheader(req);
    uint32_t next_allocated = get_allocated(next);
    uint32_t prev_allocated = get_allocated(prev);

    // 根据相邻块状态进行不同处理
    if (next_allocated == ALLOCATED && prev_allocated == ALLOCATED)
    {
        // 情况1：前后都已分配，直接转为空闲
        set_allocated(req, FREE);            // 标记当前块为空闲
        set_allocated(req_footer, FREE);     // 更新脚部状态
        insert_free_block(req);
    }
    else if (next_allocated == FREE && prev_allocated == ALLOCATED)
    {
        // 情况2：与后一个空闲块合并
        delete_free_block(next);
        uint64_t one_free = merge_blocks_as_free(req, next);
        insert_free_block(one_free);
    }
    else if (next_allocated == ALLOCATED && prev_allocated == FREE)
    {
        // 情况3：与前一个空闲块合并
        delete_free_block(prev);
        uint64_t one_free = merge_blocks_as_free(prev, req);
        insert_free_block(one_free);
    }
    else if (next_allocated == FREE && prev_allocated == FREE)
    {
        // 情况4：与前后空闲块合并
        delete_free_block(prev);
        delete_free_block(next);
        uint64_t one_free = merge_blocks_as_free(merge_blocks_as_free(prev, req), next);
        insert_free_block(one_free);
    }
}

/* ------------------------------------- */
/*  调试和正确性检查                     */
/* ------------------------------------- */

// 堆正确性检查
void check_heap_correctness()
{
    int linear_free_counter = 0;
    uint64_t p = get_firstblock();
    while(p != NIL && p <= get_lastblock())
    {
        // 基本属性检查
        assert(p % 8 == 4);
        assert(get_firstblock() <= p && p <= get_lastblock());

        // 头部和尾部一致性
        uint64_t f = get_footer(p);
        uint32_t blocksize = get_blocksize(p);
        if (blocksize != 8)
        {
            assert(get_blocksize(p) == get_blocksize(f));
            assert(get_allocated(p) == get_allocated(f));
        }

        // 检查没有连续的空闲块（必须合并）
        if (get_allocated(p) == FREE)
        {
            linear_free_counter += 1;
        }
        else
        {
            linear_free_counter = 0;
        }
        assert(linear_free_counter <= 1);

        p = get_nextheader(p);
    }
}

// 打印块信息（调试用）
static void block_info_print(uint64_t h)
{
    uint32_t a = get_allocated(h);
    uint32_t s = get_blocksize(h);
    uint64_t f = get_footer(h);

    uint32_t hv = *(uint32_t *)&heap[h];
    uint32_t fv = *(uint32_t *)&heap[f];

    uint32_t p8 = (hv >> 1) & 0x1;
    uint32_t b8 = (hv >> 2) & 0x1;
    uint32_t rb = (fv >> 1) & 0x1;

    printf("H:%lu,\tF:%lu,\tS:%u,\t(A:%u,RB:%u,B8:%u,P8:%u)\n", h, f, s, a, rb, b8, p8);
}

// 打印所有堆块（调试用）
static void heap_blocks_print()
{
    printf("============\nheap blocks:\n");
    uint64_t h = get_firstblock();
    int i = 0;
    while (i < (HEAP_MAX_SIZE / 8) && h != NIL && h < get_epilogue())
    {
        block_info_print(h);
        h = get_nextheader(h);
    }
    printf("============\n");
}
