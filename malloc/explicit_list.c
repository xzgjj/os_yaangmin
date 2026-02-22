/* BCST - Introduction to Computer Systems
 * Author:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * This project (code repository and videos) is exclusively owned by yangminz 
 * and shall not be used for commercial and profitting purpose 
 * without yangminz's permission.
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include "../headers/allocator.h"
#include "../headers/algorithm.h"

// block8.c 中的函数声明 - 管理小内存块（8字节）
void small_list_init();
void small_list_insert(uint64_t free_header);
void small_list_delete(uint64_t free_header);
linkedlist_internal_t small_list;  // 小内存块链表
void small_list_check_free_blocks();

/* ------------------------------------- */
/*  空闲块链表的节点操作函数              */
/* ------------------------------------- */

// 比较两个节点是否相同
static int compare_nodes(uint64_t first, uint64_t second)
{
    return !(first == second);
}

// 判断节点是否为空
static int is_null_node(uint64_t node_id)
{
    return node_id == NULL_ID;
}

// 获取前一个空闲块的地址
static uint64_t get_prevfree(uint64_t header_vaddr)
{
    return get_field32_block_ptr(header_vaddr, MIN_EXPLICIT_FREE_LIST_BLOCKSIZE, 4);
}

// 获取下一个空闲块的地址
uint64_t get_nextfree(uint64_t header_vaddr)
{
    return get_field32_block_ptr(header_vaddr, MIN_EXPLICIT_FREE_LIST_BLOCKSIZE, 8);
}

// 设置前一个空闲块的地址
static int set_prevfree(uint64_t header_vaddr, uint64_t prev_vaddr)
{
    set_field32_block_ptr(header_vaddr, prev_vaddr, MIN_EXPLICIT_FREE_LIST_BLOCKSIZE, 4);
    return 1;
}

// 设置下一个空闲块的地址
static int set_nextfree(uint64_t header_vaddr, uint64_t next_vaddr)
{
    set_field32_block_ptr(header_vaddr, next_vaddr, MIN_EXPLICIT_FREE_LIST_BLOCKSIZE, 8);
    return 1;
}

// 空闲块链表节点操作接口定义
static linkedlist_node_interface i_free_block =
{
    .compare_nodes = &compare_nodes,
    .is_null_node = &is_null_node,
    .get_node_prev = &get_prevfree,
    .set_node_prev = &set_prevfree,
    .get_node_next = &get_nextfree,
    .set_node_next = &set_nextfree,
};

/* ------------------------------------- */
/*  显式空闲链表操作函数                  */
/* ------------------------------------- */

// 更新链表头节点
static int update_head(linkedlist_internal_t *this, uint64_t block_vaddr)
{
    if (this == NULL)
    {
        return 0;
    }
    
    // 验证地址合法性
    assert(block_vaddr == NULL_ID || (get_firstblock() <= block_vaddr && block_vaddr <= get_lastblock()));
    assert(block_vaddr == NULL_ID || block_vaddr % 8 == 4);  // 头部对齐检查
    assert(block_vaddr == NULL_ID || get_blocksize(block_vaddr) >= MIN_EXPLICIT_FREE_LIST_BLOCKSIZE);

    this->head = block_vaddr;
    return 1;
}

// 显式空闲链表全局变量
linkedlist_internal_t explicit_list;

// 初始化显式空闲链表
void explist_list_init()
{
    explicit_list.head = NULL_ID;  // 链表初始为空
    explicit_list.count = 0;
    explicit_list.update_head = &update_head;
}

// 在显式空闲链表中搜索满足大小的空闲块
uint64_t explicit_list_search(uint32_t free_blocksize)
{
    // 遍历显式空闲链表
    uint64_t b = explicit_list.head;
    uint32_t counter_copy = explicit_list.count;
    for (int i = 0; i < counter_copy; ++ i)
    {
        uint32_t b_blocksize = get_blocksize(b);
        uint32_t b_allocated = get_allocated(b);

        // 找到满足大小且空闲的块
        if (b_allocated == FREE && free_blocksize <= b_blocksize)
        {
            return b;
        }
        else
        {
            b = get_nextfree(b);
        }
    }

    return NIL;  // 未找到
}

// 向显式空闲链表插入空闲块
void explicit_list_insert(uint64_t free_header)
{
    // 参数检查
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(free_header % 8 == 4);
    assert(get_blocksize(free_header) >= MIN_EXPLICIT_FREE_LIST_BLOCKSIZE);//最小块大小约束块必须至少容纳 4 + 8 + 8 = 20 字节
    assert(get_allocated(free_header) == FREE);

    // 调用通用链表插入函数，更新四个指针:前后块2个，新块2个
    linkedlist_internal_insert(&explicit_list, &i_free_block, free_header);//传入链表头指针地址、迭代器地址和要插入的块地址
}

// 从显式空闲链表删除空闲块
void explicit_list_delete(uint64_t free_header)
{
    // 参数检查
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(free_header % 8 == 4);  //8字节对齐地址偏移4字节
    assert(get_blocksize(free_header) >= MIN_EXPLICIT_FREE_LIST_BLOCKSIZE);
    // assert(get_allocated(free_header) == FREE); // 分配时也可能需要删除

    // 从链表中删除并清空前驱后继指针；2个指针（前后块的连接）
    linkedlist_internal_delete(&explicit_list, &i_free_block, free_header);
    set_prevfree(free_header, NIL);
    set_nextfree(free_header, NIL);//清理指针:将前驱和后继指针设为NIL
}

/* ------------------------------------- */
/*  调试和验证函数                        */
/* ------------------------------------- */

// 外部函数声明 - 检查链表正确性
extern void check_size_list_correctness(
    linkedlist_internal_t *list, linkedlist_node_interface *i_node, 
    uint32_t min_size, uint32_t max_size);

// 打印显式空闲链表内容（调试用）
static void explicit_list_print()
{
    uint64_t p = explicit_list.head;
    printf("explicit free list <{%lu},{%lu}>:\n", explicit_list.head, explicit_list.count);
    for (int i = 0; i < explicit_list.count; ++ i)
    {
        printf("<%lu:%u/%u> ", p, get_blocksize(p), get_allocated(p));
        p = get_nextfree(p);
    }
    printf("\n");
}

// 检查16字节块链表的正确性
void check_block16_correctness()
{
    check_size_list_correctness(&explicit_list, &i_free_block, 16, 16);
}

/* ------------------------------------- */
/*  显式空闲链表的主要实现函数            */
/* ------------------------------------- */

// 初始化空闲块管理系统
int explicit_list_initialize_free_block()
{
    uint64_t first_header = get_firstblock();
    
    // 初始化第一个块的指针（指向自身，形成循环链表）
    set_prevfree(first_header, first_header);
    set_nextfree(first_header, first_header);

    // 初始化显式空闲链表
    explist_list_init();
    explicit_list_insert(first_header);

    // 初始化小内存块（8字节）链表
    small_list_init();

    return 1;
}

// 搜索满足需求的空闲块
uint64_t explicit_list_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize)
{
    // 处理小内存块请求（<=4字节有效载荷）
    if (payload_size <= 4)
    {
        *alloc_blocksize = 8;  // 最小块大小

        // 检查小内存块链表是否有可用块
        if (small_list.count != 0)
        {
            return small_list.head;
        }
    }
    else
    {
        // 计算所需块大小（包括头部和脚部）
        *alloc_blocksize = round_up(payload_size, 8) + 4 + 4;
        assert((*alloc_blocksize) >= MIN_EXPLICIT_FREE_LIST_BLOCKSIZE);
    }

    // 在显式空闲链表中搜索
    return explicit_list_search(*alloc_blocksize);
}

// 插入空闲块到相应链表
int explicit_list_insert_free_block(uint64_t free_header)
{
    // 参数检查
    assert(free_header % 8 == 4);
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(get_allocated(free_header) == FREE);

    uint32_t blocksize = get_blocksize(free_header);
    assert(blocksize % 8 == 0);
    assert(blocksize >= 8);

    // 根据块大小选择插入到不同链表
    switch (blocksize)
    {
        case 8:  // 8字节块插入小内存块链表
            small_list_insert(free_header);
            break;
        
        default:  // 大块插入显式空闲链表
            explicit_list_insert(free_header);
            break;
    }

    return 1;
}

// 从相应链表删除空闲块
int explicit_list_delete_free_block(uint64_t free_header)
{
    // 参数检查
    assert(free_header % 8 == 4);
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(get_allocated(free_header) == FREE);

    uint32_t blocksize = get_blocksize(free_header);
    assert(blocksize % 8 == 0);
    assert(blocksize >= 8);

    // 根据块大小选择从不同链表删除
    switch (blocksize)
    {
        case 8:  // 从8字节链表删除
            small_list_delete(free_header);
            break;
        
        default:  // 从显式空闲链表删除
            explicit_list_delete(free_header);
            break;
    }

    return 1;
}

// 检查所有空闲链表的正确性
void explicit_list_check_free_block()
{
    // 检查小内存块链表
    small_list_check_free_blocks();
    // 检查显式空闲链表（块大小16字节及以上）
    check_size_list_correctness(&explicit_list, &i_free_block, 16, 0xFFFFFFFF);
}