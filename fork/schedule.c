/* 
进程调度与上下文切换
 */

#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../headers/cpu.h"
#include "../headers/color.h"
#include "../headers/memory.h"
#include "../headers/interrupt.h"
#include "../headers/process.h"

// 获取当前进程的PCB
pcb_t *get_current_pcb()
{
    kstack_t *ks = (kstack_t *)get_kstack_RSP();//CPU寄存器RSP指向的内核栈地址
    pcb_t *current_pcb = ks->threadinfo.pcb; // 线程信息
    return current_pcb;
}

// 保存进程上下文
static void store_context(pcb_t *proc)
{
    context_t ctx = {
        .regs = cpu_reg,
        .flags = cpu_flags //flags (标志寄存器)
    };
    // 特别注意：RSP会被存储到上下文中
    // 但RIP不会作为上下文恢复！！！
    memcpy(&(proc->context), &ctx, sizeof(context_t));//C标准库的内存复制函数内存区域（&ctx）的内容按字节复制进程控制块(PCB)中的 context 
}

// 恢复进程上下文
static void restore_context(pcb_t *proc)
{
    // 从用户帧恢复CPU寄存器
    memcpy(&cpu_reg, &(proc->context.regs), sizeof(cpu_reg_t));
    memcpy(&cpu_flags, &(proc->context.flags), sizeof(cpu_flags_t));
}

// 操作系统调度器
void os_schedule()
{
    // 核心机制：RIP完全不更新
    // 仅通过切换kstack和页表完成进程切换

    pcb_t *pcb_old = get_current_pcb();

    // pcb_new应由调度算法选择（此处简单使用next）
    pcb_t *pcb_new = pcb_old->next;
    printf(REDSTR("    OS schedule [%ld] -> [%ld]\n"), pcb_old->pid, pcb_new->pid);

    // 上下文切换

    // 保存旧进程的上下文
    store_context(pcb_old);

    // 恢复新进程的上下文
    restore_context(pcb_new);

    // 更新TR寄存器指向的TSS
    tr_global_tss.ESP0 = get_kstack_RSP() + KERNEL_STACK_SIZE;

    // 更新CR3寄存器指向的页表
    // 这将触发MMU TLB缓存刷新
    cpu_controls.cr3 = (uint64_t)(pcb_new->mm.pgd);
}
