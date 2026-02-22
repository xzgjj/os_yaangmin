/* 
缺页异常与物理帧管理
 */

#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "../headers/cpu.h"
#include "../headers/memory.h"
#include "../headers/common.h"
#include "../headers/address.h"
#include "../headers/interrupt.h"
#include "../headers/process.h"
#include "../headers/color.h"

// 从主内存和磁盘中搜索物理地址
// TODO: 在此处触发异常14（缺页异常）
// 将特权级从用户模式（ring 3）切换到内核模式（ring 0）
// page_fault_handler(&pt[vaddr.vpn4], vaddr);

// 交换区操作函数声明
int swap_in(uint64_t saddr, uint64_t ppn);     // 从磁盘交换区换入到物理内存
int swap_out(uint64_t saddr, uint64_t ppn);    // 从物理内存换出到磁盘交换区

// 虚拟内存区域管理
vm_area_t *search_vma_vaddr(pcb_t *p, uint64_t vaddr);  // 按虚拟地址搜索VMA

// 复制物理帧（用于fork时的写时复制）
int copy_physicalframe(pte4_t *child_pte, uint64_t parent_ppn);

#define MAX_REVERSED_MAPPING_NUMBER (4)  // 反向映射的最大数量限制

// 物理页描述符结构体
typedef struct
{
    int allocated;  // 是否已分配
    int dirty;      // 脏页标志
    int time;       // LRU缓存时间戳：0表示最新使用

    /* 反向映射数组
       实际系统中：映射到anon_vma或address_space
       这里简化实现：
       限制一个物理帧最多被MAX_REVERSED_MAPPING_NUMBER个PTE共享
       使用mappings数组管理这些映射

           ** anon_vma（匿名映射）
       反向映射：从PPN到匿名VMA
       该物理帧位于匿名区域，如[stack], [heap]
       多个进程共享同一个匿名区域（发生在fork和写时复制中）
       需要通过反向映射将所有相关PTE从只读改为读写

           ** address_space（文件映射）
       反向映射：从PPN到文件支持的VMA
       该物理帧位于文件支持区域，如.text, .data
       多个进程共享同一个文件支持区域（发生在fork和写时复制中）
    */
    pte4_t *mapping[MAX_REVERSED_MAPPING_NUMBER];  // 指向共享该物理帧的所有PTE

    // 统计共享此物理帧的进程数量
    // 实际上就是mapping数组中非NULL的数量
    uint64_t reversed_counter;

    uint64_t saddr;   // 磁盘交换地址，将反向映射与磁盘交换区绑定
} pd_t;

// 每个可分页（可交换）的物理页对应一个反向映射描述符
static pd_t page_map[MAX_NUM_PHYSICAL_PAGE];  // 全局物理页描述符数组

// 获取页表项（支持多级页表遍历）
// pgd: 页全局目录基址，vaddr: 虚拟地址，level: 目标级别，allocate: 是否分配新页表
pte123_t *get_pagetableentry(pte123_t *pgd, address_t *vaddr, int level, int allocate)
{
    int vpns[4] = {  // 提取各级VPN
        vaddr->vpn1,
        vaddr->vpn2,
        vaddr->vpn3,
        vaddr->vpn4,
    };

    assert(pgd != NULL);
    assert(sizeof(pte123_t) == sizeof(pte4_t));
    assert(1 <= level && level <= 4);

    int tab_level = 1;         // 当前遍历的页表级别
    pte123_t *tab = pgd;       // 当前级别页表基址
    pte123_t *pte = NULL;      // 目标页表项指针

    // 逐级遍历页表
    while (tab_level <= level)
    {
        int vpn = vpns[tab_level - 1];  // 当前级别的VPN索引
        pte = &tab[vpn];                // 获取当前级别的PTE

        // 如果不是最后一级页表，需要继续向下遍历
        if (tab_level < 4)
        {
            if (pte->present != 1)      // 下一级页表不存在
            {
                if (allocate == 1)      // 允许分配新页表
                {
                    // 为下一级页表分配新物理页
                    // 注意：这是48位地址，高位全为0
                    // 且sizeof(pte123_t) == sizeof(pte4_t)
                    pte123_t *new_tab = (pte123_t *)KERNEL_malloc(PAGE_TABLE_ENTRY_NUM * sizeof(pte123_t));
                    if (new_tab == NULL)
                    {
                        return NULL;
                    }
                    memset(new_tab, 0, PAGE_TABLE_ENTRY_NUM * sizeof(pte123_t));
                    
                    // 设置当前PTE指向新分配的页表
                    // .paddr字段为50位
                    tab[vpn].paddr = (uint64_t)new_tab;
                    tab[vpn].present = 1;
                }
                else
                {
                    return NULL;  // 不允许分配，返回NULL
                }
            }
            // 更新tab指针，继续遍历下一级页表
            tab = (pte123_t *)((uint64_t)pte->paddr);
        }

        tab_level += 1;  // 进入下一级页表
    }

    return pte;  // 返回目标级别的PTE
}

// 初始化物理页描述符数组
void page_map_init()
{
    for (int k = 0; k < MAX_NUM_PHYSICAL_PAGE; ++ k)
    {
        page_map[k].allocated = 0;           // 标记为未分配
        page_map[k].dirty = 0;               // 初始为干净页
        page_map[k].time = 0;                // LRU时间戳初始为0
        page_map[k].reversed_counter = 0;    // 反向映射计数清零
        for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
        {
            page_map[k].mapping[i] = NULL;   // 清空反向映射数组
        }
    }
}

// 更新物理页的LRU时间戳（访问后调用）
void pagemap_update_time(uint64_t ppn)
{
    assert(0 <= ppn && ppn < MAX_NUM_PHYSICAL_PAGE);
    assert(page_map[ppn].allocated == 1);
    
    // 验证反向映射的一致性
    int reversed_count = 0;
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        if (page_map[ppn].mapping[i] != NULL)
        {
            assert(page_map[ppn].mapping[i]->present == 1);
            reversed_count += 1;
        }
    }
    assert(reversed_count == page_map[ppn].reversed_counter);

    // 全局LRU老化：所有页的时间戳加1
    for (int i = 0; i < MAX_NUM_PHYSICAL_PAGE; ++ i)
    {
        page_map[i].time += 1;
    }
    // 当前访问页时间戳重置为0（最新）
    page_map[ppn].time = 0;
}

// 标记物理页为脏页
void pagemap_dirty(uint64_t ppn)
{
    assert(0 <= ppn && ppn < MAX_NUM_PHYSICAL_PAGE);
    assert(page_map[ppn].allocated == 1);
    
    // 验证反向映射的一致性
    int reversed_count = 0;
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        if (page_map[ppn].mapping[i] != NULL)
        {
            assert(page_map[ppn].mapping[i]->present == 1);
            reversed_count += 1;
        }
    }
    assert(reversed_count == page_map[ppn].reversed_counter);

    // 标记物理页描述符为脏
    page_map[ppn].dirty = 1;
    // 同步更新所有关联的PTE的脏位
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        if (page_map[ppn].mapping[i] != NULL)
        {
            page_map[ppn].mapping[i]->dirty = 1;
        }
    }
}

// 设置物理页的磁盘交换地址（用于从交换区换入时）
void set_pagemap_swapaddr(uint64_t ppn, uint64_t swap_address)
{
    assert(0 <= ppn && ppn < MAX_NUM_PHYSICAL_PAGE);
    page_map[ppn].saddr = swap_address;  // 记录磁盘交换地址
}

// 建立四级页表项到物理页的映射（包括反向映射）
void map_pte4(pte4_t *pte, uint64_t ppn)
{
    assert(0 <= ppn && ppn < MAX_NUM_PHYSICAL_PAGE);
    // 必须使用空闲的反向映射槽位
    // assert(page_map[ppn].allocated == 0);  // 注释掉，因为可能已分配但共享
    // 确保不超过最大共享数量限制
    assert(page_map[ppn].reversed_counter < MAX_REVERSED_MAPPING_NUMBER);

    // 保存磁盘交换地址到物理页描述符
    page_map[ppn].saddr = pte->saddr;

    // 设置四级页表项
    pte->present = 1;   // 标记为存在
    pte->ppn = ppn;     // 设置物理页号
    pte->dirty = page_map[ppn].dirty ? 1 : 0;  // 共享映射时继承脏位

    // 更新物理页描述符的反向映射信息
    page_map[ppn].allocated = 1;    // 标记为已分配
    page_map[ppn].time = 0;         // 设为最近使用
    
    // 将PTE添加到反向映射数组
    int success = 0;
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        if (page_map[ppn].mapping[i] == NULL)
        {
            page_map[ppn].mapping[i] = pte;  // 记录映射关系
            success = 1;
            break;
        }
    }
    assert(success == 1);  // 必须成功找到空闲槽位
    page_map[ppn].reversed_counter += 1;  // 增加共享计数

    /*  映射建立后的状态：
        页表项：present = 1, ppn设置
        page_map[ppn]：记录pte4指针，保存交换地址
        DRAM[ppn]上的数据（脏/干净），SWAP[交换地址]上的数据
     */
}

// 解除物理页的所有映射关系（包括反向映射）
void unmapall_pte4(uint64_t ppn)
{
    assert(0 <= ppn && ppn < MAX_NUM_PHYSICAL_PAGE);
    // 该页必须已分配
    assert(page_map[ppn].allocated == 1);
    assert(page_map[ppn].reversed_counter > 0);

    // 清除物理页描述符状态
    page_map[ppn].allocated = 0;
    page_map[ppn].dirty = 0;
    page_map[ppn].time = 0;
    
    // 遍历反向映射数组，解除所有PTE的映射
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        if (page_map[ppn].mapping[i] != NULL)
        {
            // 获取PTE并清除其映射
            pte4_t *pte = page_map[ppn].mapping[i];
            assert(pte->present == 1);
            pte->pte_value = 0;      // 清空整个PTE值
            pte->present = 0;        // 标记为不存在
            
            // 将磁盘交换地址从物理页描述符转移回PTE
            // 因为该物理帧可能被其他页表重新映射
            pte->saddr = page_map[ppn].saddr;

            // 清除反向映射记录
            page_map[ppn].mapping[i] = NULL;
            page_map[ppn].reversed_counter -= 1;  // 减少共享计数
        }
    }
    assert(page_map[ppn].reversed_counter == 0);  // 确保所有映射已清除

    /*  解除映射后的状态：
        页表项：present = 0, 保存交换地址
        page_map[ppn]：不再可用
        数据在SWAP[交换地址]中（已写回）
     */
    // 现在page_map[ppn]可以被其他页表项使用
}

// 写时复制处理函数
static void copy_on_write(pte4_t *pte)
{
    // pte: 触发COW的虚拟地址对应的页表项
    assert(pte->present == 1);
    assert(pte->readonly == 1);  // COW页必须是只读的
    
    printf(BLUESTR("\t写时复制\n"));

    // 获取旧的物理页号（该页被多个进程的PTE共享）
    uint64_t old_ppn = (uint64_t)pte->ppn;
    assert(page_map[old_ppn].reversed_counter > 1);  // 必须有多于一个共享者

    // 收集剩余的映射（除了当前触发COW的PTE）
    pte4_t *remaining[MAX_REVERSED_MAPPING_NUMBER];
    int remaining_count = 0;
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        pte4_t *t = page_map[old_ppn].mapping[i];
        if (t != pte && t != NULL)
        {
            remaining[i] = t;            // 记录剩余PTE
            remaining_count += 1;
        }
        else
        {
            remaining[i] = NULL;
        }
    }

    // 解除旧物理页的所有映射（包括当前PTE和剩余PTE）
    unmapall_pte4(old_ppn);

    // 重新建立剩余PTE的映射，并更新读写权限
    for (int i = 0; i < MAX_REVERSED_MAPPING_NUMBER; ++ i)
    {
        if (remaining[i] != NULL)
        {
            assert(remaining[i]->readonly == 1);
            // 重新映射到原物理页
            map_pte4(remaining[i], old_ppn);

            if (remaining_count == 1)
            {
                // 如果只剩下一个PTE（即父进程），将其设置为可读写
                // 这种情况发生在：旧映射=[父进程,子进程]，两者都是只读
                // 新映射是[父进程]、[子进程]，都是可读写
                remaining[i]->readonly = 0;
            }
        }
    }

    // 为当前PTE分配新的物理帧并复制数据
    int success = copy_physicalframe(pte, old_ppn);
    pte->readonly = 0;  // 新页面设置为可读写
    assert(success == 1);
    assert(pte->present == 1);
    uint64_t new_ppn = (uint64_t)pte->ppn;
    assert(new_ppn != old_ppn);  // 确保新页与旧页不同

    printf(BLUESTR("\tPTE<%p> 从Frame[%ld]移除。新分配Frame[%ld]\n"),
        pte, old_ppn, new_ppn);
}

// 缺页异常处理主函数
void fix_pagefault()
{
    // 从当前进程控制块获取页全局目录
    pcb_t *pcb = get_current_pcb();
    // 与CR3寄存器中的值完全相同
    pte123_t *pgd = pcb->mm.pgd;

    // 从MMU寄存器获取触发缺页的虚拟地址
    address_t vaddr = {.address_value = mmu_vaddr_pagefault};

    // 获取四级页表项（如果不存在则分配新页表）
    pte4_t *pte = (pte4_t *)get_pagetableentry(pgd, &vaddr, 4, 1);

#ifdef USE_FORK_COW
    // 检查VMA中的读写权限（支持fork的写时复制）
    vm_area_t *area = search_vma_vaddr(pcb, vaddr.vaddr_value);
    if (area == NULL)
    {
        // 不在任何VMA中，地址非法
        assert(0);
    }
    else
    {
        // 在VMA中找到地址
        if (pte->readonly == 1 &&           // 页表项标记为只读
            area->vma_mode.write == 1)      // 但VMA允许写操作
        {
            copy_on_write(pte);  // 触发写时复制
        }
        else
        {
            assert(0);  // 其他情况不应发生
        }

        return;  // 写时复制处理完毕
    }
#endif

    // 第1步：尝试从DRAM中获取空闲物理页
    // 内核的职责是管理物理内存
    for (int i = 0; i < MAX_NUM_PHYSICAL_PAGE; ++ i)
    {
        if (page_map[i].allocated == 0)  // 找到空闲物理页
        {
            // 建立映射关系
            map_pte4(pte, i);
         
            printf(BLUESTR("\t缺页处理：使用空闲物理页 %d\n"), i);
            return;  // 成功处理
        }
    }

    // 第2步：无空闲物理页，选择LRU干净页作为牺牲页
    // 这种情况不需要磁盘交换（直接覆盖干净页）
    int lru_ppn = -1;
    int lru_time = -1;
    for (int i = 0; i < MAX_NUM_PHYSICAL_PAGE; ++ i)
    {
        // 寻找最久未使用的干净页
        if (page_map[i].dirty == 0 && 
            lru_time < page_map[i].time)
        {
            lru_time = page_map[i].time;
            lru_ppn = i;
        }
    }
    
    // 找到合适的牺牲页
    if (-1 != lru_ppn && lru_ppn < MAX_NUM_PHYSICAL_PAGE)
    {
        // 通过反向映射找到牺牲页对应的页表项并解除映射
        unmapall_pte4(lru_ppn);

        // 从磁盘加载所需页面到牺牲页的物理位置
        swap_in(pte->saddr, lru_ppn);
        // 建立新映射
        map_pte4(pte, lru_ppn);

        printf(BLUESTR("\t缺页处理：丢弃干净页 %d 作为牺牲页\n"), lru_ppn);
        return;  // 成功处理
    }

    // 第3步：既无空闲页也无干净页，选择LRU脏页作为牺牲页
    // 需要将脏页写回磁盘（交换出去）
    lru_ppn = -1;
    lru_time = -1;
    for (int i = 0; i < MAX_NUM_PHYSICAL_PAGE; ++ i)
    {
        // 寻找最久未使用的页（无论脏干净）
        if (lru_time < page_map[i].time)
        {
            lru_time = page_map[i].time;
            lru_ppn = i;
        }
    }
    assert(0 <= lru_ppn && lru_ppn < MAX_NUM_PHYSICAL_PAGE);  // 必须找到牺牲页

    // 将脏页写回磁盘
    swap_out(page_map[lru_ppn].saddr, lru_ppn);

    // 解除牺牲页的映射
    unmapall_pte4(lru_ppn);

    // 从磁盘加载所需页面
    swap_in(pte->saddr, lru_ppn);
    // 建立新映射
    map_pte4(pte, lru_ppn);

    printf(BLUESTR("\t缺页处理：写回并使用物理页 %d\n"), lru_ppn);
}

// 分配物理帧给指定页表项
int allocate_physicalframe(pte4_t *pte)
{
    // 查找空闲物理页
    for (int i = 0; i < MAX_NUM_PHYSICAL_PAGE; ++ i)
    {
        if (page_map[i].allocated == 0)  // 找到空闲页
        {
            map_pte4(pte, i);  // 建立映射
            return 1;  // 成功
        }
    }

    return 0;  // 失败
}

/*  为子进程复制物理帧（用于fork）
    新帧应包含与父进程完全相同的数据
    -----------------
    parent_ppn: 要复制的父进程物理页号
    child_pte: 要映射的子进程四级页表项
    返回值：1成功，0失败
 */
int copy_physicalframe(pte4_t *child_pte, uint64_t parent_ppn)
{
    assert(0 <= parent_ppn && parent_ppn < MAX_NUM_PHYSICAL_PAGE);
    
    // 为子进程分配新物理帧
    if (allocate_physicalframe(child_pte) == 1)
    {
        uint64_t ppn = child_pte->ppn;  // 获取分配的物理页号
        // 从父进程复制数据到子进程
        memcpy(&pm[ppn << PHYSICAL_PAGE_OFFSET_LENGTH],
            &pm[parent_ppn << PHYSICAL_PAGE_OFFSET_LENGTH], PAGE_SIZE);
        return 1;  // 成功
    }
    
    // TODO && 注意！！：实际系统中，可能需要淘汰牺牲页来为子帧提供空间
    // 但在我们的简化实现中，如果父帧可能被淘汰，这是不好的
    // 因此fork应该失败
    return 0;  // 分配失败
}

// 检查是否有足够的空闲帧
int enough_frames(int request_num)
{
    int free_num = 0;
    // 1 遍历统计空闲物理页数量
    for (int i = 0; i < MAX_NUM_PHYSICAL_PAGE; ++ i)
    {
        if (page_map[i].allocated == 0) //检查每个物理页的分配状态
        {
            free_num += 1;
        }
    }
    
    // 2判断是否满足需求
    if (request_num <= free_num)
    {
        return 1;  // 足够
    }
    else
    {
        return 0;  // 不足
    }
}
