
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "../headers/allocator.h"
#include "../headers/algorithm.h"

// --- 8字节小块链表管理 ---
void small_list_init();                                         // 初始化8字节空闲链表
void small_list_insert(uint64_t free_header);                   // 向8字节链表插入空闲块
void small_list_delete(uint64_t free_header);                   // 从8字节链表删除空闲块
linkedlist_internal_t small_list;                               // 8字节链表结构体实例
void small_list_check_free_blocks();                            // 校验8字节链表一致性

// --- 16字节小块链表管理 ---
void explist_list_init();                                       // 初始化16字节显式链表
uint64_t explicit_list_search(uint64_t free_blocksize);         // 搜索满足条件的16字节块
void explicit_list_insert(uint64_t free_header);                // 向16字节链表插入空闲块
void explicit_list_delete(uint64_t free_header);                // 从16字节链表删除空闲块
linkedlist_internal_t explicit_list;                            // 16字节链表结构体实例
uint64_t get_nextfree(uint64_t header_vaddr);                   // 获取下一个空闲块虚拟地址
void check_block16_correctness();                               // 校验16字节链表正确性

void bst_internal_print(uint64_t node, rbtree_node_interface *i_node); // 打印树内部结构

/* ------------------------------------- */
/* 红黑树节点操作接口实现 (针对堆内存块)  */
/* ------------------------------------- */

static int compare_nodes(uint64_t first, uint64_t second)        // 比较两个节点地址是否相同
{
    return !(first == second);
}

static int is_null_node(uint64_t header_vaddr)                  // 判断节点地址是否为空或非法
{
    if (get_firstblock() <= header_vaddr &&
        header_vaddr <= get_lastblock() &&
        header_vaddr % 8 == 4)
    {
        return 0;
    }
    return 1;
}

static uint64_t get_redblack_tree_parent(uint64_t header_vaddr) // 获取节点中的父指针字段
{
    return get_field32_block_ptr(header_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 4);
}

static uint64_t get_redblack_tree_left(uint64_t header_vaddr)   // 获取节点中的左孩子指针字段
{
    return get_field32_block_ptr(header_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 8);
}

static uint64_t get_redblack_tree_right(uint64_t header_vaddr)  // 获取节点中的右孩子指针字段
{
    return get_field32_block_ptr(header_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 12);
}

static rb_color_t get_redblack_tree_color(uint64_t header_vaddr)// 获取节点颜色(存放在footer中)
{
    if (header_vaddr == NIL)
    {
        return COLOR_BLACK;
    }

    assert(get_prologue() <= header_vaddr && 
        header_vaddr <= get_epilogue());
    assert(header_vaddr % 8 == 4);
    assert(get_blocksize(header_vaddr) >= MIN_REDBLACK_TREE_BLOCKSIZE);

    uint64_t footer_vaddr = get_footer(header_vaddr);
    uint32_t footer_value = *(uint32_t *)&heap[footer_vaddr];
    return (rb_color_t)((footer_value >> 1) & 0x1);
}

static uint64_t get_redblack_tree_key(uint64_t header_vaddr)    // 获取节点的搜索键值(即块大小)
{
    uint32_t blocksize = get_blocksize(header_vaddr);
    return blocksize;
}

static int set_redblack_tree_parent(uint64_t header_vaddr, uint64_t prev_vaddr) // 设置父节点指针
{
    set_field32_block_ptr(header_vaddr, prev_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 4);
    return 1;
}

static int set_redblack_tree_left(uint64_t header_vaddr, uint64_t left_vaddr)   // 设置左孩子指针
{
    set_field32_block_ptr(header_vaddr, left_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 8);
    return 1;
}

static int set_redblack_tree_right(uint64_t header_vaddr, uint64_t right_vaddr) // 设置右孩子指针
{
    set_field32_block_ptr(header_vaddr, right_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 12);
    return 1;
}

static int set_redblack_tree_color(uint64_t header_vaddr, rb_color_t color)      // 设置节点颜色
{
    if (header_vaddr == NIL)
    {
        return 0;
    }

    assert(color == COLOR_BLACK || color == COLOR_RED);
    assert(get_prologue() <= header_vaddr && 
        header_vaddr <= get_epilogue());
    assert(header_vaddr % 8 == 4);
    assert(get_blocksize(header_vaddr) >= MIN_REDBLACK_TREE_BLOCKSIZE);

    uint64_t footer_vaddr = get_footer(header_vaddr);
    *(uint32_t *)&heap[footer_vaddr] &= 0xFFFFFFFD;             // 清除颜色位
    *(uint32_t *)&heap[footer_vaddr] |= ((color & 0x1) << 1);

    return 1;
}

static int set_redblack_tree_key(uint64_t header_vaddr, uint64_t blocksize)     // 设置节点的键值(块大小)
{
    assert((blocksize & 0xFFFFFFFF00000000) == 0);
    set_blocksize(header_vaddr, (uint32_t)blocksize);// 更新块头部的size字段
    return 1;
}

// 绑定红黑树操作函数到接口结构体
static rbtree_node_interface i_node = 
{
    .construct_node = NULL,
    .destruct_node = NULL,
    .compare_nodes = &compare_nodes,
    .is_null_node = &is_null_node,
    .get_parent = &get_redblack_tree_parent,
    .set_parent = &set_redblack_tree_parent,
    .get_leftchild = &get_redblack_tree_left,
    .set_leftchild = &set_redblack_tree_left,
    .get_rightchild = &get_redblack_tree_right,
    .set_rightchild = &set_redblack_tree_right,
    .get_color = &get_redblack_tree_color,
    .set_color = &set_redblack_tree_color,
    .get_key = &get_redblack_tree_key,
    .set_key = &set_redblack_tree_key,
};

/* ------------------------------------- */
/* 红黑树高级封装操作                    */
/* ------------------------------------- */

static int update_root(rbtree_internal_t *this, uint64_t block_vaddr)           // 更新红黑树的根节点地址
{
    if (this == NULL)
    {
        return 0;
    }
    
    assert(block_vaddr == NULL_ID ||
        (get_firstblock() <= block_vaddr && block_vaddr <= get_lastblock()));
    assert(block_vaddr == NULL_ID || 
        block_vaddr % 8 == 4);
    assert(block_vaddr == NULL_ID || 
        get_blocksize(block_vaddr) >= MIN_REDBLACK_TREE_BLOCKSIZE);

    this->root = block_vaddr;  // 更新全局树根指针
    return 1;
}

static rbtree_internal_t rbt;                                                   // 定义红黑树管理实例

static void redblack_tree_init()                                                // 初始化红黑树结构
{
    rbt.root = NULL_ID;            // 初始化为空树
    rbt.update_root = &update_root;// 绑定根更新回调
}

static void redblack_tree_print()                                               // 打印当前红黑树内容
{
    bst_internal_print(rbt.root, &i_node);
}

static void redblack_tree_insert(uint64_t node_ptr)                             // 向树中插入一个空闲块节点
{
    set_redblack_tree_parent(node_ptr, NIL);
    set_redblack_tree_left(node_ptr, NIL);
    set_redblack_tree_right(node_ptr, NIL);
    set_redblack_tree_color(node_ptr, COLOR_RED);// 新插入节点默认为红

    rbt_internal_insert(&rbt, &i_node, node_ptr);// 调用通用红黑树插入
}

static void redblack_tree_delete(uint64_t node_ptr)                             // 从树中删除一个空闲块节点
{
    rbt_internal_delete(&rbt, &i_node, node_ptr);// 调用通用红黑树删除

    set_redblack_tree_parent(node_ptr, NIL);  // 清理指针引用
    set_redblack_tree_left(node_ptr, NIL);
    set_redblack_tree_right(node_ptr, NIL);
}

static uint64_t redblack_tree_search(uint32_t size)                             // 在树中搜索满足大小的最佳适配块
{
    return bst_internal_find_succ(&rbt, &i_node, (uint64_t)size);
}

/* ------------------------------------- */
/* 分配器核心实现接口                    */
/* ------------------------------------- */

int redblack_tree_initialize_free_block()                                       // 初始化所有空闲块管理结构
{
    uint64_t first_header = get_firstblock();
    
    redblack_tree_init();
    set_redblack_tree_parent(first_header, NIL);
    set_redblack_tree_left(first_header, NIL);
    set_redblack_tree_right(first_header, NIL);
    redblack_tree_insert(first_header);

    explist_list_init();
    small_list_init();

    return 1;
}

uint64_t redblack_tree_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize) // 搜索可用空闲块(按策略分流)
{
    if (payload_size <= 4)        // 极小请求分流到8字节块
    {
        *alloc_blocksize = 8;
        if (small_list.count != 0)
        {
            return small_list.head;
        }
    }
    else
    {
        *alloc_blocksize = round_up(payload_size, 8) + 4 + 4; // 计算对齐后的总块大小
    }
    
    if ((*alloc_blocksize) == 16)    // 16字节请求分流到显式链表
    {
        uint64_t b16 = explicit_list_search(*alloc_blocksize);
        if (b16 != NIL)
        {
            return b16;
        }
    }

    return redblack_tree_search(*alloc_blocksize);  // 大于16字节请求在树中搜索
}

int redblack_tree_insert_free_block(uint64_t free_header)                       // 根据块大小插入对应的管理容器
{
    assert(free_header % 8 == 4);
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(get_allocated(free_header) == FREE);

    uint32_t blocksize = get_blocksize(free_header);
    assert(blocksize % 8 == 0);
    assert(blocksize >= 8);

    switch (blocksize)
    {
        case 8:
            small_list_insert(free_header);
            break;
        case 16:
            explicit_list_insert(free_header);
            break;
        default:
            redblack_tree_insert(free_header); // >= 24 存入红黑树
            break;
    }
    return 1;
}

int redblack_tree_delete_free_block(uint64_t free_header)                       // 根据块大小从对应容器中删除块
{
    assert(free_header % 8 == 4);
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(get_allocated(free_header) == FREE);

    uint32_t blocksize = get_blocksize(free_header);
    assert(blocksize % 8 == 0);
    assert(blocksize >= 8);

    switch (blocksize)
    {
        case 8:
            small_list_delete(free_header);
            break;
        case 16:
            explicit_list_delete(free_header);
            break;
        default:
            redblack_tree_delete(free_header);
            break;
    }
    return 1;
}

void redblack_tree_check_free_block()                                           // 全局空闲块结构检查
{
    small_list_check_free_blocks();  // 检查8字节链表
    check_block16_correctness();      // 检查16字节链表
}