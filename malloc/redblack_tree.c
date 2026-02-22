
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "../headers/allocator.h"
#include "../headers/algorithm.h"

static int internal_heap_init(); // 内部堆初始化函数声明
void tree_internal_print(rbtree_internal_t *tree, rbtree_node_interface *i_node); // 树内部打印函数

/* ------------------------------------- */
/*  接口实现                              */
/* ------------------------------------- */

#ifdef REDBLACK_TREE

int heap_init() // 堆初始化入口函数
{
    return internal_heap_init();
}
#endif

#define MIN_REDBLACK_TREE_BLOCKSIZE (24) // 红黑树节点最小块大小

/* ------------------------------------- */
/*  树块结构操作                           */
/* ------------------------------------- */

static int destruct_node(uint64_t header_vaddr) // 节点析构（空实现）
{
    return 1;
}

static int compare_nodes(uint64_t first, uint64_t second) // 比较两个节点地址
{
    return !(first == second);
}

static int is_null_node(uint64_t header_vaddr) // 判断是否为NIL节点
{
    if (get_firstblock() <= header_vaddr &&
        header_vaddr <= get_lastblock() &&
        header_vaddr % 8 == 4)
    {
        return 0;
    }
    return 1;
}

static uint64_t get_redblack_tree_parent(uint64_t header_vaddr) // 获取父节点指针
{
    return get_field32_block_ptr(header_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 4);
}

static uint64_t get_redblack_tree_left(uint64_t header_vaddr) // 获取左子节点指针
{
    return get_field32_block_ptr(header_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 8);
}

static uint64_t get_redblack_tree_right(uint64_t header_vaddr) // 获取右子节点指针
{
    return get_field32_block_ptr(header_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 12);
}

static rb_color_t get_redblack_tree_color(uint64_t header_vaddr) // 获取节点颜色
{
    if (header_vaddr == NIL)
    {
        return COLOR_BLACK;
    }

    // 从footer中读取颜色位（第1位）
    uint64_t footer_vaddr = get_footer(header_vaddr);
    uint32_t footer_value = *(uint32_t *)&heap[footer_vaddr];
    return (rb_color_t)((footer_value >> 1) & 0x1);
}

static uint64_t get_redblack_tree_key(uint64_t header_vaddr) // 获取节点键值（块大小）
{
    uint32_t blocksize = get_blocksize(header_vaddr);
    return blocksize;
}

static int set_redblack_tree_parent(uint64_t header_vaddr,
    uint64_t prev_vaddr) // 设置父节点指针
{
    set_field32_block_ptr(header_vaddr, prev_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 4);
    return 1;
}

static int set_redblack_tree_left(uint64_t header_vaddr, 
    uint64_t left_vaddr) // 设置左子节点指针
{
    set_field32_block_ptr(header_vaddr, left_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 8);
    return 1;
}

static int set_redblack_tree_right(uint64_t header_vaddr, 
    uint64_t right_vaddr) // 设置右子节点指针
{
    set_field32_block_ptr(header_vaddr, right_vaddr, 
        MIN_REDBLACK_TREE_BLOCKSIZE, 12);
    return 1;
}

static int set_redblack_tree_color(uint64_t header_vaddr, rb_color_t color) // 设置节点颜色
{
    if (header_vaddr == NIL)
    {
        return 0;
    }

    // 将颜色写入footer的第1位
    uint64_t footer_vaddr = get_footer(header_vaddr);
    *(uint32_t *)&heap[footer_vaddr] &= 0xFFFFFFFD;
    *(uint32_t *)&heap[footer_vaddr] |= ((color & 0x1) << 1);

    return 1;
}

static int set_redblack_tree_key(uint64_t header_vaddr, uint64_t blocksize) // 设置节点键值
{
    set_blocksize(header_vaddr, (uint32_t)blocksize);
    return 1;
}

// 红黑树节点操作接口结构体
static rbtree_node_interface i_node = 
{
    .construct_node = NULL,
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
/*  红黑树操作                             */
/* ------------------------------------- */

static int update_root(rbtree_internal_t *this, uint64_t block_vaddr) // 更新树根节点
{
    if (this == NULL)
    {
        return 0;
    }
    
    this->root = block_vaddr;
    return 1;
}

// 全局红黑树实例
static rbtree_internal_t rbt;

static void redblack_tree_init() // 红黑树初始化
{
    rbt.root = NULL_ID;
    rbt.update_root = &update_root;
}

static void redblack_tree_insert(uint64_t node_ptr) // 红黑树插入节点
{
    // 初始化节点指针和颜色
    set_redblack_tree_parent(node_ptr, NIL);
    set_redblack_tree_left(node_ptr, NIL);
    set_redblack_tree_right(node_ptr, NIL);
    set_redblack_tree_color(node_ptr, COLOR_RED);

    bst_internal_insert(&rbt, &i_node, node_ptr); // 调用BST插入
}

static void redblack_tree_delete(uint64_t node_ptr) // 红黑树删除节点
{
    uint64_t db_parent = NIL;
    bst_internal_delete(&rbt, &i_node, node_ptr,0,&db_parent); // 调用BST删除

    // 清理节点指针
    set_redblack_tree_parent(node_ptr, NIL);
    set_redblack_tree_left(node_ptr, NIL);
    set_redblack_tree_right(node_ptr, NIL);
}

static uint64_t redblack_tree_search(uint32_t size) // 红黑树搜索（按大小）
{
    return bst_internal_find_succ(&rbt, &i_node, (uint64_t)size); // 查找大小合适的块
}

/* ------------------------------------- */
/*  实现部分                              */
/* ------------------------------------- */

static int internal_heap_init() // 内部堆初始化实现
{
    // 清零堆内存
    for (int i = 0; i < HEAP_MAX_SIZE / 8; i += 8)
    {
        *(uint64_t *)&heap[i] = 0;
    }

    heap_start_vaddr = 0;
    heap_end_vaddr = 4096;

    // 设置prologue块
    uint64_t prologue_header = get_prologue();
    set_blocksize(prologue_header, 8);
    set_allocated(prologue_header, ALLOCATED);

    uint64_t prologue_footer = prologue_header + 4;
    set_blocksize(prologue_footer, 8);
    set_allocated(prologue_footer, ALLOCATED);

    // 设置epilogue块
    uint64_t epilogue = get_epilogue();
    set_blocksize(epilogue, 0);
    set_allocated(epilogue, ALLOCATED);

    // 设置第一个空闲块
    uint64_t first_header = get_firstblock();
    set_blocksize(first_header, 4096 - 4 - 8 - 4);
    set_allocated(first_header, FREE);
    set_redblack_tree_color(first_header, COLOR_BLACK);

    uint64_t first_footer = get_footer(first_header);
    set_blocksize(first_footer, 4096 - 4 - 8 - 4);
    set_allocated(first_footer, FREE);
    set_redblack_tree_color(first_footer, COLOR_BLACK);

    // 初始化第一个块的树指针
    set_redblack_tree_parent(first_header, NULL_ID);
    set_redblack_tree_left(first_header, NULL_ID);
    set_redblack_tree_right(first_header, NULL_ID);

    // 初始化红黑树并插入第一个块
    redblack_tree_init();
    redblack_tree_insert(first_header);

    return 1;
}
