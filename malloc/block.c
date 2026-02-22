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
#include <signal.h>
#include "headers/allocator.h"

// Round up to next multiple of n:
// if (x == k * n)
// return x
// else, x = k * n + m and m < n
// return (k + 1) * n
uint64_t round_up(uint64_t x, uint64_t n)
{
    return n * ((x + n - 1) / n);
}

/* ------------------------------------- */
/*  Block Operations                     */
/* ------------------------------------- */

#define AF_BIT (0)
#define P8_BIT (1)
#define B8_BIT (2)

static void set_bit(uint64_t vaddr, int bit_offset)
{
    uint32_t vector = 1 << bit_offset;

    assert((vaddr & 0x3) == 0);
    assert(get_prologue() <= vaddr && vaddr <= get_epilogue());

    *(uint32_t *)&heap[vaddr] |= vector;
}

static void reset_bit(uint64_t vaddr, int bit_offset)
{
    uint32_t vector = 1 << bit_offset;

    assert((vaddr & 0x3) == 0);
    assert(get_prologue() <= vaddr && vaddr <= get_epilogue());

    *(uint32_t *)&heap[vaddr] &= (~vector);
}

static int is_bit_set(uint64_t vaddr, int bit_offset)
{
    assert((vaddr & 0x3) == 0);
    assert(get_prologue() <= vaddr && vaddr <= get_epilogue());

    return (*(uint32_t *)&heap[vaddr] >> bit_offset) & 1;
}

static void check_block8_correctness(uint64_t vaddr)
{
    if (vaddr == NIL)
    {
        return;
    }
    assert(vaddr % 4 == 0);
    assert(get_prologue() <= vaddr && vaddr <= get_epilogue());

    if (vaddr % 8 == 4)
    {
        // header
        assert(is_bit_set(vaddr, B8_BIT) == 1);

        uint64_t next_header = vaddr + 8;
        // B8 cannot be epilogue
        assert(next_header <= get_epilogue());
        assert(is_bit_set(next_header, P8_BIT) == 1);
        
        if (get_allocated(vaddr) == ALLOCATED)
        {
            assert((*(uint32_t *)&heap[vaddr] & 0xFFFFFFF8) == 8);
        }
    }
    else if (vaddr % 8 == 0)
    {
        // footer
        uint64_t next_header = vaddr + 4;
        assert(next_header <= get_epilogue());
        assert(is_bit_set(next_header, P8_BIT) == 1);
        vaddr -= 4;
        assert(is_bit_set(vaddr, B8_BIT) == 1);
        
        if (get_allocated(vaddr) == ALLOCATED)
        {
            assert((*(uint32_t *)&heap[vaddr] & 0xFFFFFFF8) == 8);
        }
    }
    else
    {
        assert(0);
    }
}

static int is_block8(uint64_t vaddr)
{
    if (vaddr == NIL || vaddr == get_epilogue())
    {
        return 0;
    }
    assert(get_prologue() <= vaddr && vaddr < get_epilogue());

    if (vaddr % 8 == 4)
    {
        // header
        if (is_bit_set(vaddr, B8_BIT) == 1)
        {    
#ifdef DEBUG_MALLOC
            check_block8_correctness(vaddr);
#endif
            return 1;
        }
    }
    else if (vaddr % 8 == 0)
    {
        // footer
        uint64_t next_header = vaddr + 4;
        if (is_bit_set(next_header, P8_BIT) == 1)
        {
#ifdef DEBUG_MALLOC
            check_block8_correctness(vaddr - 4);
#endif
            return 1;
        }
    }
    return 0;
}

// applicapable for both header & footer获取内存块大小的函数（适用于头部或尾部）
uint32_t get_blocksize(uint64_t header_vaddr)
{
    if (header_vaddr == NIL) // 1 如果传入的地址是NIL（空指针），则返回0
    {
        return 0;
    }

    assert(get_prologue() <= header_vaddr && header_vaddr <= get_epilogue());
    assert((header_vaddr & 0x3) == 0x0);  // header & footer should be 4 bytes alignment地址必须是4字节对齐（最后3位为0）

    if (is_block8(header_vaddr) == 1)
    {
#ifdef DEBUG_MALLOC
        check_block8_correctness(header_vaddr);// 调试模式下验证小块正确性
#endif
        return 8;
    }
    else
    {
        // B8 is unset - an ordinary block
        // 1获取该字节的地址;2 获取字节数组中的字节引用 3 强制转换 4 解引用
        return (*(uint32_t *)&heap[header_vaddr] & 0xFFFFFFF8);//清零低3位（存储分配器标志：已分配/已释放/前一块空闲等）
    }
}

// applicapable for both header & footer
void set_blocksize(uint64_t header_vaddr, uint32_t blocksize)
{
    if (header_vaddr == NIL)
    {
        return;
    }

    assert(get_prologue() <= header_vaddr && header_vaddr <= get_epilogue());
    assert((header_vaddr & 0x3) == 0x0);  // header & footer should be 4 bytes alignment
    assert((blocksize & 0x7) == 0x0);   // block size should be 8 bytes aligned
    // for last block, the virtual block size is still 8n
    // we imagine there is a footer in another physical page
    // but it actually does not exist

    uint64_t next_header_vaddr;
    if (blocksize == 8)
    {
        // small block is special
        if (header_vaddr % 8 == 0)
        {
            // do not set footer of small block
            // reset to header
            header_vaddr = header_vaddr - 4;
        }
        next_header_vaddr = header_vaddr + 8;

        set_bit(header_vaddr, B8_BIT);
        if (next_header_vaddr <= get_epilogue())
        {
            set_bit(next_header_vaddr, P8_BIT);
        }

        if (get_allocated(header_vaddr) == FREE)
        {
            // free 8-byte does not set block size
            return;
        }
        // else, set header blocksize 8
    }
    else
    {
        if (header_vaddr % 8 == 4)
        {
            // header
            next_header_vaddr = header_vaddr + blocksize;
        }
        else
        {
            next_header_vaddr = header_vaddr + 4;
        }

        reset_bit(header_vaddr, B8_BIT);
        if (next_header_vaddr <= get_epilogue())
        {
            reset_bit(next_header_vaddr, P8_BIT);
        }
    }

    *(uint32_t *)&heap[header_vaddr] &= 0x00000007; // reset size
    *(uint32_t *)&heap[header_vaddr] |= blocksize;  // set size

#ifdef DEBUG_MALLOC
    if (blocksize == 8)
    {
        check_block8_correctness(header_vaddr);
    }
#endif
}

// applicapable for both header & footer for ordinary blocks
// header only for small block 8-Byte获取分配状态
uint32_t get_allocated(uint64_t header_vaddr)
{
    if (header_vaddr == NIL)
    {
        // NULL can be considered as allocated 处理空指针情况（视为已分配）
        return ALLOCATED;
    }

    // 断言地址在堆边界内且4字节对齐
    assert(get_prologue() <= header_vaddr && header_vaddr <= get_epilogue());
    assert((header_vaddr & 0x3) == 0x0);

    if (header_vaddr % 8 == 0)   //1特殊情况 当地址为8字节对齐时（可能是尾部或小块内部）
    {
        // footer
        // check if 8-byte small block
        uint64_t next_header_vaddr = header_vaddr + 4;//尾部+4
        if (next_header_vaddr <= get_epilogue()) //2 
        {
            // check P8 bit of next检查下一个块的P8位（8字节小块标记）
            if (is_bit_set(next_header_vaddr, P8_BIT) == 1)  //3 P8=1 → 当前为小块内部
            {
                // current block is 8-byte, no footer. check header instead
                header_vaddr -= 4;  //  回退到头部     
#ifdef DEBUG_MALLOC
                check_block8_correctness(header_vaddr); // 当前是8字节小块：无独立尾部，需回退到真实头部
#endif
            }
            // else, current block has footer  否则是普通块，当前地址作为尾部直接使用
        }
        else
        {
            // this is block is epilogue but it's 8X 地址越界（应为堆末尾但对齐异常）
            assert(0);
        }
    }

    // header提取分配状态位（最低位）
    return (*(uint32_t *)&heap[header_vaddr] & 0x1);
}

// applicapable for both header & footer
void set_allocated(uint64_t header_vaddr, uint32_t allocated)
{
    if (header_vaddr == NIL)
    {
        return;
    }

    assert(get_prologue() <= header_vaddr && header_vaddr <= get_epilogue());
    assert((header_vaddr & 0x3) == 0x0);  // header & footer should be 4 bytes alignment

    if (header_vaddr % 8 == 0)
    {
        // footer
        // check if 8-byte small block
        uint64_t next_header_vaddr = header_vaddr + 4;
        if (next_header_vaddr <= get_epilogue())
        {
            // check P8 bit of next
            if (is_bit_set(next_header_vaddr, P8_BIT) == 1)
            {
                // current block is 8-byte, no footer. check header instead
                header_vaddr -= 4;
#ifdef DEBUG_MALLOC
                check_block8_correctness(header_vaddr);
#endif
            }
            // else, current block has footer
        }
        else
        {
            // this is block is epilogue but it's 8X
            assert(0);
        }
    }

    *(uint32_t *)&heap[header_vaddr] &= 0xFFFFFFFE;  // 读-改-写：先清零，再设置;清零最低位
    *(uint32_t *)&heap[header_vaddr] |= (allocated & 0x1); // 2：设置新值
}

uint64_t get_payload(uint64_t vaddr) //获取载荷地址
{
    if (vaddr == NIL)
    {
        return NIL;
    }    
    assert(get_firstblock() <= vaddr && vaddr < get_epilogue());

    // vaddr can be:
    // 1. starting address of the block (8 * n + 4)
    // 2. starting address of the payload (8 * m)
    assert((vaddr & 0x3) == 0);

    // this round up will handle `vaddr == NIL` situation
    return round_up(vaddr, 8);//	地址对齐
}

uint64_t get_header(uint64_t vaddr)  //头部地址
{
    if (vaddr == NIL)
    {
        return NIL;
    }    
    assert(get_prologue() <= vaddr && vaddr <= get_epilogue());

    // vaddr can be:
    // 1. starting address of the block (8 * n + 4)
    // 2. starting address of the payload (8 * n + 8)
    assert((vaddr & 0x3) == 0);
    
    return round_up(vaddr, 8) - 4;//回退
}

// 获取内存块的尾部地址（用于内存分配器）
// vaddr: 块起始地址(8n+4)或载荷起始地址(8m)
// 返回: 尾部地址（8字节对齐），NIL输入返回NIL
uint64_t get_footer(uint64_t vaddr)
{
    if (vaddr == NIL) return NIL;  // 空指针处理

    assert(get_prologue() <= vaddr && vaddr < get_epilogue());  // 地址范围检查
    assert(vaddr % 8 == 4);  // 必须满足8n+4格式

    uint64_t header_vaddr = get_header(vaddr);  //块起始地址 获取头部地址
    uint64_t footer_vaddr = header_vaddr + get_blocksize(header_vaddr) - 4;  //头部地址 + 块大小 - 4 计算尾部位置

    assert(get_firstblock() < footer_vaddr && footer_vaddr < get_epilogue());  // 尾部有效性
    assert(footer_vaddr % 8 == 0);  // 尾部必须8字节对齐

    return footer_vaddr;
}

/* ------------------------------------- */
/*  Heap Operations                      */
/* ------------------------------------- */

//Block 地址推导
uint64_t get_nextheader(uint64_t vaddr)  //下一个块头部地址)
{
    if (vaddr == NIL || vaddr == get_epilogue())
    {
        return NIL;
    }// 边界检查

    assert(get_prologue() <= vaddr && vaddr < get_epilogue());// 地址范围检查

    // vaddr can be:
    // 1. starting address of the block (8 * n + 4)
    // 2. starting address of the payload (8 * m)
    uint64_t header_vaddr = get_header(vaddr);// 获取当前块头部地址
    uint32_t block_size = get_blocksize(header_vaddr);// 获取当前块大小

    uint64_t next_header_vaddr = header_vaddr + block_size;// 下一个头部 = 当前头部 + 块大小
    assert(get_firstblock() < next_header_vaddr &&
        next_header_vaddr <= get_epilogue());// 结果有效性
    
    return next_header_vaddr;
}

uint64_t get_prevheader(uint64_t vaddr)
{
    // 边界检查：如果给定地址是NIL或序言块(prologue)，则没有前一个块
    if (vaddr == NIL || vaddr == get_prologue())
    {
        return NIL;
    }

    // 断言：给定地址必须在有效堆范围内
    assert(get_firstblock() <= vaddr && vaddr <= get_epilogue());

    // 获取当前块的头部地址
    uint64_t header_vaddr = get_header(vaddr);
    // 从堆中读取头部值（32位）
    uint32_t header_value = *(uint32_t *)&heap[header_vaddr];
    uint64_t prev_header_vaddr;

    // 检查P8位（位0010，即第1位）是否被设置
    if (is_bit_set(header_vaddr, P8_BIT) == 1)
    {
        // P8位设置：前一个块是8字节小块
        // 8字节块结构：[4字节头部][4字节数据]，没有脚部
        prev_header_vaddr = header_vaddr - 8;

        // 调试模式下检查8字节块的正确性
#ifdef DEBUG_MALLOC
        check_block8_correctness(prev_header_vaddr);
#endif
        return prev_header_vaddr;
    }
    else
    {
        // P8位未设置：前一个块大于8字节
        // 这些块有脚部（footer），位于块的末尾，存储与头部相同的信息

        // 前一个块的脚部地址 = 当前头部地址 - 4字节
        uint64_t prev_footer_vaddr = header_vaddr - 4;

        // 从脚部读取前一个块的大小
        uint32_t prev_blocksize = get_blocksize(prev_footer_vaddr);

        // 计算前一个块的头部地址：当前头部 - 前一个块的大小
        prev_header_vaddr = header_vaddr - prev_blocksize;

        // 调试断言：验证计算结果的正确性
        assert(get_prologue() <= prev_header_vaddr &&
            prev_header_vaddr < get_epilogue());
        // 验证头部和脚部存储的信息一致
        assert(get_blocksize(prev_header_vaddr) == get_blocksize(prev_footer_vaddr));
        assert(get_allocated(prev_header_vaddr) == get_allocated(prev_footer_vaddr));

        return prev_header_vaddr;
    }
}


uint64_t get_firstblock() // 获取第一个内存块的地址
{
    assert(heap_end_vaddr > heap_start_vaddr);
    assert((heap_end_vaddr - heap_start_vaddr) % 4096 == 0);
    assert(heap_start_vaddr % 4096 == 0);

    // 4 for the not in use   heap_start_vaddr 保留区域(4B)起始处保留4字节未使用区域
    // 8 for the prologue block  接着是8字节的序言块 序言块之后才是第一个有效内存块
    return get_prologue() + 8;
}

uint64_t get_lastblock()  // 获取最后一个内存块的地址
{
    assert(heap_end_vaddr > heap_start_vaddr);
    assert((heap_end_vaddr - heap_start_vaddr) % 4096 == 0);//序言和尾声块固定堆的边界，防止越界访问，并为分配器提供可靠的起点和终点。
    assert(heap_start_vaddr % 4096 == 0);

    //边界标记和块间导航:尾声块头部，堆边界标记
    //尾声块仅用于标记堆终点，本身不可分配，直接返回 epilogue_header 会指向错误的边界标记.而非实际可用块。
    uint64_t epilogue_header = get_epilogue();  // 尾声块(epilogue)位于堆末尾，头部向前查找前一个块的头部
    return get_prevheader(epilogue_header);//返回前一个块
}

uint64_t get_prologue()   // 获取序言块的地址
{
    assert(heap_end_vaddr > heap_start_vaddr);
    assert((heap_end_vaddr - heap_start_vaddr) % 4096 == 0);
    assert(heap_start_vaddr % 4096 == 0);

    // 4 for the not in use
    return heap_start_vaddr + 4;
}

uint64_t get_epilogue()  // 获取尾声块的地址
{
    assert(heap_end_vaddr > heap_start_vaddr);
    assert((heap_end_vaddr - heap_start_vaddr) % 4096 == 0);
    assert(heap_start_vaddr % 4096 == 0);

    // epilogue block is having header only
    return heap_end_vaddr - 4;
}

int is_firstblock(uint64_t vaddr)  //判断给定虚拟地址是否是堆中第一个内存块
{
    if (vaddr == NIL)
    {
        return 0;
    }

    // vaddr can be:
    // 1. starting address of the block (8 * n + 4) 块的起始地址（8 * n + 4，指向块头）
    // 2. starting address of the payload (8 * m)   有效载荷的起始地址（8 * m，指向数据开始处）
    assert(get_firstblock() <= vaddr && vaddr < get_epilogue());
    assert((vaddr & 0x3) == 0x0);

    uint64_t header_vaddr = get_header(vaddr);
    
    if (header_vaddr == get_firstblock())  // 检查这个块头地址是否等于第一个块的地址
    {
        // it is the last block  如果是，说明这是第一个块（也是特殊情况下可能的"最后一个块"）
        // it does not have any footer   注意：第一个块没有前一个块的footer（因为它是第一个）
        return 1;
    }

    // no, it's not the last block
    // it should have footer
    return 0;
}

int is_lastblock(uint64_t vaddr)
{
    if (vaddr == NIL)
    {
        return 0;
    }

    // vaddr can be:
    // 1. starting address of the block (8 * n + 4)
    // 2. starting address of the payload (8 * m)
    assert(get_firstblock() <= vaddr && vaddr < get_epilogue());
    assert((vaddr & 0x3) == 0x0);

    uint64_t header_vaddr = get_header(vaddr);
    uint32_t blocksize = get_blocksize(header_vaddr);

    if (header_vaddr + blocksize == get_epilogue())   // 块头地址 + 块总大小 是否等于堆的结束标记地址
    {
        // it is the last block  如果相等，说明这个块紧挨着结束标记，是最后一个块
        // it does not have any footer
        return 1;
    }

    // no, it's not the last block  如果不相等，说明后面还有其他块，不是最后一个块
    // it should have footer
    return 0;
}

/* ------------------------------------- */
/*  Free Block as Data Structure         */
/* ------------------------------------- */

// 从指定块的头部偏移位置读取一个32位块指针
//内存块的前 4 字节用于存储块头信息（如块大小、标志位等），用户数据从第 4 字节开始
uint64_t get_field32_block_ptr(uint64_t header_vaddr, uint32_t min_blocksize, uint32_t offset)
{
    if (header_vaddr == NIL) return NIL;  // 空地址直接返回

    // 前置条件检查（调试时生效）：
    assert(get_firstblock() <= header_vaddr && header_vaddr <= get_lastblock());  // 地址在堆范围内
    assert(header_vaddr % 8 == 4);       // 地址满足特定对齐要求
    assert(get_blocksize(header_vaddr) >= min_blocksize);  // 块尺寸足够大
    assert(offset % 4 == 0);             // 偏移量是4的倍数

    // 从堆中读取32位值并零扩展为64位
    uint32_t vaddr_32 = *(uint32_t *)&heap[header_vaddr + offset];
    return (uint64_t)vaddr_32;
}

// 向指定块的头部偏移位置写入一个32位块指针
//header_vaddr 和 block_ptr 实际指向的是用户数据区的起始地址
void set_field32_block_ptr(uint64_t header_vaddr, uint64_t block_ptr, uint32_t min_blocksize, uint32_t offset)
{
    if (header_vaddr == NIL) return;  // 空地址直接返回

    // 前置条件检查（调试时生效）：
    assert(get_firstblock() <= header_vaddr && header_vaddr <= get_lastblock());  // 块地址有效
    assert(header_vaddr % 8 == 4);       // 地址对齐要求
    assert(get_blocksize(header_vaddr) >= min_blocksize);  // 块尺寸足够大

    // 指针有效性检查（或空指针）
    assert(block_ptr == NIL || (get_firstblock() <= block_ptr && block_ptr <= get_lastblock()));
    assert(block_ptr == NIL || block_ptr % 8 == 4);       // 指针对齐要求
    assert(block_ptr == NIL || get_blocksize(block_ptr) >= min_blocksize);  // 指向块尺寸有效

    assert(offset % 4 == 0);  // 偏移量对齐要求

    // 确保指针是32位值（高32位为0）
    assert((block_ptr >> 32) == 0);

    // 写入低32位到堆内存
    *(uint32_t *)&heap[header_vaddr + offset] = (uint32_t)(block_ptr & 0xFFFFFFFF);
}
