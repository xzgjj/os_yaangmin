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
#include "../headers/allocator.h"
#include "../headers/algorithm.h"

// block8.c
// 管理小内存块（8字节块）的实现

// 小块链表相关函数声明
void small_list_init();                // 初始化小块空闲链表
void small_list_insert(uint64_t free_header);  // 向小块链表插入空闲块
void small_list_delete(uint64_t free_header);  // 从删除小块链表移除空闲块
linkedlist_internal_t small_list;     // 小块空闲链表结构
void small_list_check_free_blocks();   // 检查小块链表一致性

// 最小隐式空闲链表块大小（8字节）
#define MIN_IMPLICIT_FREE_LIST_BLOCKSIZE (8)

// 初始化隐式空闲链表
int implicit_list_initialize_free_block()
{
    // 初始化小块链表
    small_list_init();
    return 1;  // 成功
}

// 搜索空闲块（隐式空闲链表实现）
uint64_t implicit_list_search_free_block(uint32_t payload_size, uint32_t *alloc_blocksize)
{
    // 检查小块请求（payload <= 4字节）且小块链表非空
    if (payload_size <= 4 && small_list.count != 0)
    {
        *alloc_blocksize = 8;  // 分配8字节块
        return small_list.head; // 返回小块链表头节点
    }

    // 计算所需块大小：payload向上取整8字节 + 头部(4) + 尾部(4)
    uint32_t free_blocksize = round_up(payload_size, 8) + 4 + 4;
    *alloc_blocksize = free_blocksize;

    // 遍历整个堆查找空闲块
    uint64_t b = get_firstblock();
    while (b <= get_lastblock())
    {
        uint32_t b_blocksize = get_blocksize(b);   // 获取当前块大小
        uint32_t b_allocated = get_allocated(b);   // 获取分配状态

        // 找到足够大的空闲块
        if (b_allocated == FREE && free_blocksize <= b_blocksize)
        {
            return b;  // 返回该块头部位置
        }
        else
        {
            b = get_nextheader(b);  // 移动到下一个块
        }
    }

    return NIL;  // 未找到合适空闲块
}

// 插入空闲块到隐式链表:LIFO插入到链表头部
int implicit_list_insert_free_block(uint64_t free_header)
{
    // 断言：块地址有效且是空闲的
    assert(free_header % 8 == 4);
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(get_allocated(free_header) == FREE);  // 空闲状态检查

    uint32_t blocksize = get_blocksize(free_header);
    assert(blocksize % 8 == 0);   // 块大小需8字节对齐
    assert(blocksize >= 8);       // 块大小至少8字节

    // 根据块大小分类处理
    switch (blocksize)
    {
        case 8:  // 8字节小块
            small_list_insert(free_header);  // 插入小块链表
            break;

        default:  // 其他大小块（当前无操作）
            break;
    }

    return 1;
}

// 从隐式链表删除空闲块
int implicit_list_delete_free_block(uint64_t free_header)
{
    // 断言：块地址有效且是空闲的
    assert(free_header % 8 == 4);
    assert(get_firstblock() <= free_header && free_header <= get_lastblock());
    assert(get_allocated(free_header) == FREE);

    uint32_t blocksize = get_blocksize(free_header);
    assert(blocksize % 8 == 0);   // 块大小需8字节对齐
    assert(blocksize >= 8);       // 块大小至少8字节

    // 根据块大小分类处理
    switch (blocksize)
    {
        case 8:  // 8字节小块
            small_list_delete(free_header);  // 从小块链表删除
            break;

        default:  // 其他大小块（当前无操作）
            break;
    }

    return 1;
}

// 检查空闲块状态（调试用）
void implicit_list_check_free_block()
{
    small_list_check_free_blocks();  // 检查小块链表
}
