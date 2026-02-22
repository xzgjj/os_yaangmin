/* 

 */

#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../headers/cpu.h"
#include "../headers/memory.h"
#include "../headers/interrupt.h"
#include "../headers/syscall.h"
#include "../headers/process.h"

// 来自页错误处理模块的函数声明
int copy_physicalframe(pte4_t *child_pte, uint64_t parent_ppn);
int enough_frames(int request_num);
void map_pte4(pte4_t *pte, uint64_t ppn);

static pcb_t *fork_naive_copy(pcb_t *parent_pcb);  // 朴素复制fork实现
static pcb_t *fork_cow(pcb_t *parent_pcb);         // 写时复制fork实现

uint64_t syscall_fork()
{
    pcb_t *parent = get_current_pcb();  // 获取当前进程父进程PCB
    pcb_t *child = NULL;

    // 根据编译选项选择fork实现方式
#if defined(USE_FORK_NAIVE_COPY)
    child = fork_naive_copy(parent);
#elif defined(USE_FORK_COW)
    child = fork_cow(parent);
#endif

    if (child == NULL)  // 创建子进程失败
    {
        return 0;
    }

    return 1;  // 成功
}

// 实现部分

static uint64_t get_newpid()
{
    // 查找当前进程中的最大PID
    pcb_t *p = get_current_pcb();
    pcb_t *x = p;
    uint64_t max_pid = p->pid;
    while (x->next != p)  // 遍历进程链表
    {
        max_pid = max_pid < x->pid ? x->pid : max_pid;  // 更新最大PID
        x = x->next;
    }
    return max_pid + 1;  // 返回新PID
}

// 更新用户栈帧中的返回值
void update_userframe_returnvalue(pcb_t *p, uint64_t retval)
{
    p->context.regs.rax = retval;  // 更新PCB中的rax寄存器上下文
    uint64_t uf_vaddr = (uint64_t)p->kstack + KERNEL_STACK_SIZE 
                        - sizeof(trapframe_t) - sizeof(userframe_t);
    userframe_t *uf = (userframe_t *)uf_vaddr;  // 计算用户栈帧地址
    uf->regs.rax = retval;  // 栈帧中的rax同时更新内核栈中保存的用户栈帧副本
}

// 复制虚拟内存区域 确保子进程知道自己的虚拟地址空间布局。
static void copy_vmareas(pcb_t *src, pcb_t *dst) 
{
#ifdef USE_FORK_COW  // 仅在写时复制模式下需要
    assert(src != NULL && dst != NULL);

    // 初始化目标进程的VMA链表 重置子进程的 VMA 链表头 head 和计数 count，并复制父进程的 update_head 父子进程VMA的起止地址完全一致
    dst->mm.vma.head = 0;
    dst->mm.vma.count = 0;
    dst->mm.vma.update_head = src->mm.vma.update_head;

    if (src->mm.vma.count == 0)  // 源进程没有VMA
    {
        return;
    }

    // 遍历源进程的所有VMA
    vm_area_t *src_vma = (vm_area_t *)src->mm.vma.head;
    for (int i = 0; i < src->mm.vma.count; ++ i)
    {
        // 为子进程分配新的VMA结构
        vm_area_t *dst_vma = KERNEL_malloc(sizeof(vm_area_t));
        dst_vma->vma_start = src_vma->vma_start;  // 复制起始地址
        dst_vma->vma_end = src_vma->vma_end;      // 复制结束地址
        dst_vma->mode_value = src_vma->mode_value; // 复制访问权限
        strcpy(dst_vma->filepath, src_vma->filepath); // 复制文件路径
        dst_vma->rbt_color = src_vma->rbt_color;   // 复制红黑树颜色

        // 将新VMA添加到子进程
        vma_add_area(dst, dst_vma);

        // 移动到父进程的下一个VMA1
        src_vma = src_vma->next;
    }

    assert(dst->mm.vma.count == src->mm.vma.count);  // 验证数量一致
#endif
}

// 复制页表（递归实现）叶子页表（第4级）实现写时复制
static pte123_t *copy_pagetable(pte123_t *src, int level)
{
    // 参数验证
    assert(src != NULL);
    assert(level >= 1 && level <= 4);  // 页表级别必须在有效范围内

    // 为目标页表分配一页内存
    pte123_t *dst = KERNEL_malloc(sizeof(pte123_t) * PAGE_TABLE_ENTRY_NUM);

    // 检查内存分配是否成功
    if (dst == NULL)
    {
        return NULL;  // 内存分配失败
    }

    // 复制当前页表内容
    memcpy(dst, src, sizeof(pte123_t) * PAGE_TABLE_ENTRY_NUM);

    if (level == 4)  // 1 叶子页表处理 达到第4级页表（叶子页表）
    {
#ifdef USE_FORK_COW  // 写时复制处理
        //2  设置所有pte4为只读，触发保护错误
        for (int j = 0; j < PAGE_TABLE_ENTRY_NUM; ++ j)
        {
            if (src[j].present == 1)  // 3 有效的pte4
            {
                pte4_t *pte = (pte4_t *)&dst[j];

                // 设置父子进程页表项为只读
                pte->readonly = 1;
                (&src[j])->readonly = 1;

                // 更新页映射表
                uint64_t ppn = (uint64_t)(((pte4_t *)&src[j])->ppn);
                map_pte4((pte4_t *)&dst[j], ppn);
            }
            else
            {
                // TODO: 处理交换出的物理帧f
            }
        }
#endif
        return dst;
    }

    // 非叶子页表处理（level 1-3）：递归复制下级页表
    // 注意：level参数范围应为1-4，由调用者保证

    // 遍历所有页表项，递归复制下级页表
    for (int i = 0; i < PAGE_TABLE_ENTRY_NUM; ++i)
    {
        if (src[i].present == 1)
        {
            // 递归复制下级页表
            pte123_t *src_child = (pte123_t *)(uint64_t)src[i].paddr;
            pte123_t *dst_child = copy_pagetable(src_child, level + 1);

            // 检查递归复制是否成功
            if (dst_child == NULL)
            {
                // 递归复制失败，需要清理当前页表已分配的内存
                // 注意：这里简化处理，只释放当前页表，不递归释放可能已分配的下级页表
                // 在实际生产系统中，需要完整的递归清理
                KERNEL_free(dst);
                return NULL;  // 复制失败
            }
            else
            {
                // 更新当前页表项指向新复制的下级页表
                dst[i].paddr = (uint64_t)dst_child;
            }
        }
        // 如果present=0，dst[i]已经通过memcpy复制了src[i]的内容（present=0）
        // 因此无需特殊处理
    }

    return dst;
}

// 复制用户物理帧（朴素复制用） 写时复制基础  递归复制源页表中所有有效物理帧到目标页表
static void copy_userframes(pte123_t *src, pte123_t *dst, int level)
{
    if (level == 4)  // 叶子页表 实现进程fork时的内存映射复制
    {
        pte4_t *parent_pt = (pte4_t *)src;
        pte4_t *child_pt = (pte4_t *)dst;

        // 复制所有有效的物理帧
        for (int j = 0; j < PAGE_TABLE_ENTRY_NUM; ++ j)
        {
            if (parent_pt[j].present == 1)  // 有效的页表项
            {
                // 复制物理帧到子进程
                int copy_ = copy_physicalframe(&child_pt[j], parent_pt[j].ppn);
                assert(copy_ == 1);  // 确保复制成功
            }
        }

        return;
    }

    // 递归遍历下级页表
    for (int i = 0; i < PAGE_TABLE_ENTRY_NUM; ++ i)
    {
        if (src[i].present == 1)  // 有效的页表项
        {
            pte123_t *src_next = (pte123_t *)(uint64_t)(src[i].paddr);
            pte123_t *dst_next = (pte123_t *)(uint64_t)(dst[i].paddr);
            copy_userframes(src_next, dst_next, level + 1);
        }
    }
}

// 计算需要的物理帧数量 用于内存资源评估
static int get_childframe_num(pte123_t *p, int level)
{
    int count = 0;

    if (level == 4)  // 叶子页表
    {
        for (int i = 0; i < PAGE_TABLE_ENTRY_NUM; ++ i)
        {
            if (p[i].present == 1)  // 有效的页表项
            {
                count += 1;  // 计数物理帧
            }
        }
    }
    else
    {
        // 递归统计下级页表
        for (int i = 0; i < PAGE_TABLE_ENTRY_NUM; ++ i)
        {
            if (p[i].present == 1)  // 有效的页表项
            {
                count += get_childframe_num(
                    (pte123_t *)(uint64_t)p[i].paddr, level + 1);
            }
        }
    }

    return count;
}

// 页表项物理地址掩码（清除低12位）
#define PAGE_TABLE_ENTRY_PADDR_MASK (~((0xffffffffffffffff >> 12) << 12))

// 比较两个页表是否相同（用于调试）
static int compare_pagetables(pte123_t *p, pte123_t *q, int level)
{
    for (int i = 0; i < PAGE_TABLE_ENTRY_NUM; ++ i)  //1 
    {
        // 比较页表项内容（忽略低12位）
        if ((p[i].pte_value & PAGE_TABLE_ENTRY_PADDR_MASK) != 
            (q[i].pte_value & PAGE_TABLE_ENTRY_PADDR_MASK))
        {
            assert(0);  // 页表项不匹配，终止
        }

        if (level < 4 && p[i].present == 1 &&  //2 逐项递归复制下级页表 
            compare_pagetables(
                (pte123_t *)(uint64_t)p[i].paddr, 
                (pte123_t *)(uint64_t)q[i].paddr, level + 1) == 0)
        {
            assert(0);  // 下级页表不匹配
        }
        else if (level == 4 && p[i].present == 1) 
        {
            // 比较物理帧内容
            int p_ppn = p[i].paddr;
            int q_ppn = q[i].paddr;
            assert(memcmp(&pm[p_ppn << 12], &pm[q_ppn << 12], PAGE_SIZE) == 0);
        }

    }

    return 1;  // 所有比较通过
}

// 复制PCB结构  通过深度拷贝父进程的控制结构、内核栈和内存空间来创建子进程
static pcb_t *copy_pcb(pcb_t *parent_pcb)
{
    // 1 分配子进程PCB
    pcb_t *child_pcb = KERNEL_malloc(sizeof(pcb_t));
    if (child_pcb == NULL)  // 分配失败
    {
        return NULL;
    }
    memcpy(child_pcb, parent_pcb, sizeof(pcb_t));  // 复制父进程PCB

    // 更新子进程PID
    child_pcb->pid = get_newpid();

    // 2 为子进程分配对齐的内核栈
    kstack_t *child_kstack = aligned_alloc(KERNEL_STACK_SIZE, KERNEL_STACK_SIZE);
    memcpy(child_kstack, (kstack_t *)parent_pcb->kstack, sizeof(kstack_t));
    child_pcb->kstack = child_kstack;
    child_kstack->threadinfo.pcb = child_pcb;  // 设置栈中的PCB指针

    // 设置子进程上下文中的栈指针
    child_pcb->context.regs.rsp = (uint64_t)child_kstack + KERNEL_STACK_SIZE -
                                    sizeof(trapframe_t) - sizeof(userframe_t);

    //3  将子进程PCB插入进程链表（插入到父进程后面）
    // 双向循环链表插入：在parent_pcb之后插入child_pcb
    pcb_t *next_pcb = parent_pcb->next;  // 保存原来的下一个进程

    // 设置child_pcb的前驱和后继
    child_pcb->prev = parent_pcb;
    child_pcb->next = next_pcb;

    // 更新相邻节点的指针
    parent_pcb->next = child_pcb;
    next_pcb->prev = child_pcb;

    // 验证链表完整性（仅调试用）
    assert(child_pcb->next->prev == child_pcb);
    assert(child_pcb->prev->next == child_pcb);

    // 设置fork返回值：父进程返回子进程PID，子进程返回0
    update_userframe_returnvalue(parent_pcb, child_pcb->pid);
    update_userframe_returnvalue(child_pcb, 0);

    // 复制父进程页表
    child_pcb->mm.pgd = copy_pagetable(parent_pcb->mm.pgd, 1);

    // 复制虚拟内存区域
    copy_vmareas(parent_pcb, child_pcb);

    // 刷新TLB
#if defined(USE_TLB_HARDWARE) && defined(USE_PAGETABLE_VA2PA)
    flush_tlb();
#endif

    return child_pcb;
}

// 朴素复制fork实现
static pcb_t *fork_naive_copy(pcb_t *parent_pcb)
{
    // 检查是否有足够物理帧
    int needed_userframe_num = get_childframe_num(parent_pcb->mm.pgd, 1);
    if (enough_frames(needed_userframe_num) == 0)  // 内存不足
    {
        update_userframe_returnvalue(parent_pcb, -1);  // 设置错误返回值
        return NULL;
    }

    // 复制PCB
    pcb_t *child_pcb = copy_pcb(parent_pcb);
    assert(child_pcb != NULL);

    // 直接复制物理帧内容
    copy_userframes(parent_pcb->mm.pgd, child_pcb->mm.pgd, 1);
    // 验证页表复制正确性
    assert(compare_pagetables(child_pcb->mm.pgd, parent_pcb->mm.pgd, 1) == 1);

    return child_pcb;
}

// 写时复制fork实现
static pcb_t *fork_cow(pcb_t *parent_pcb)
{
    // 仅复制PCB和页表，不复制物理帧
    pcb_t *child_pcb = copy_pcb(parent_pcb);
    assert(child_pcb != NULL);

    return child_pcb;
}
