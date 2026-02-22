/* BCST - Introduction to Computer Systems
 * Author:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * This project (code repository and videos) is exclusively owned by yangminz 
 * and shall not be used for commercial and profitting purpose 
 * without yangminz's permission.
 */

#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "../headers/cpu.h"
#include "../headers/memory.h"
#include "../headers/common.h"
#include "../headers/algorithm.h"
#include "../headers/address.h"
#include "../headers/instruction.h"
#include "../headers/interrupt.h"
#include "../headers/process.h"
#include "../headers/color.h"

// 声明页表管理相关函数
void map_pte4(pte4_t *pte, uint64_t ppn);  // 映射页表项到物理页
void unmapall_pte4(uint64_t ppn);          // 解除所有页表映射
void page_map_init();                      // 初始化页映射系统
void pagemap_dirty(uint64_t ppn);          // 标记页面为脏页
void pagemap_update_time(uint64_t ppn);    // 更新页面访问时间
void set_pagemap_swapaddr(uint64_t ppn, uint64_t swap_address);  // 设置页面交换地址
uint64_t allocate_swappage(uint64_t ppn);  // 分配交换页面
pte123_t *get_pagetableentry(pte123_t *pgd, address_t *vaddr, int level, int allocate);  // 获取页表项

// 链接页表层级结构
static void link_page_table(pte123_t *pgd, pte123_t *pud, pte123_t *pmd, pte4_t *pt,
    int ppn, address_t *vaddr)
{
    int vpn1 = vaddr->vpn1;  // 提取虚拟地址的VPN1字段
    int vpn2 = vaddr->vpn2;  // 提取虚拟地址的VPN2字段
    int vpn3 = vaddr->vpn3;  // 提取虚拟地址的VPN3字段
    int vpn4 = vaddr->vpn4;  // 提取虚拟地址的VPN4字段

    // 建立PGD到PUD的映射
    (&(pgd[vpn1]))->paddr = (uint64_t)&pud[0];  // 设置PGD项指向PUD基址
    (&(pgd[vpn1]))->present = 1;                // 标记PGD项存在

    // 建立PUD到PMD的映射
    (&(pud[vpn2]))->paddr = (uint64_t)&pmd[0];  // 设置PUD项指向PMD基址
    (&(pud[vpn2]))->present = 1;                // 标记PUD项存在

    // 建立PMD到PT的映射
    (&(pmd[vpn3]))->paddr = (uint64_t)&pt[0];   // 设置PMD项指向页表基址
    (&(pmd[vpn3]))->present = 1;                // 标记PMD项存在

    // 建立PT到物理页的映射
    (&(pt[vpn4]))->ppn = ppn;                  // 设置页表项的物理页号
    (&(pt[vpn4]))->present = 1;                // 标记页表项存在

    map_pte4(&(pt[vpn4]), ppn);                // 更新页表映射状态
}

#ifdef USE_FORK_NAIVE_COPY
// 测试传统fork的完全复制机制
static void TestFork_naive()
{
    printf("================\nTesting fork <Naive Copy> ...\n");

    // 初始化CPU寄存器和程序计数器
    cpu_reg.rsp = 0x7ffffffee0f0;  // 设置栈指针
    cpu_pc.rip = 0x00400000;      // 设置指令指针
    address_t code_addr = {.address_value = cpu_pc.rip};  // 代码地址
    address_t stack_addr = {.address_value = cpu_reg.rsp}; // 栈地址

    page_map_init();  // 初始化页映射系统

    // 创建进程控制块，用于触发页错误
    pcb_t p1;
    memset(&p1, 0, sizeof(pcb_t));  // 清零进程控制块
    p1.pid = 1;                     // 设置进程ID
    // 进程链表自循环，确保切换时仍为p1
    p1.next = &p1;
    p1.prev = &p1;

    // 准备PGD（页全局目录）
    pte123_t p1_pgd[512];
    memset(&p1_pgd, 0, sizeof(pte123_t) * 512);  // 清零PGD
    p1.mm.pgd = &p1_pgd[0];                      // 设置进程的PGD

    // 准备代码页表
    pte123_t p1_pud[512];  // 页上级目录
    pte123_t p1_pmd[512];  // 页中间目录
    pte4_t   p1_pt[512];   // 页表
    memset(&p1_pud, 0, sizeof(pte123_t) * 512);  // 清零PUD
    memset(&p1_pmd, 0, sizeof(pte123_t) * 512);  // 清零PMD
    memset(&p1_pt, 0, sizeof(pte123_t) * 512);   // 清零页表
    // 链接代码页表层级
    link_page_table(&p1_pgd[0], &p1_pud[0], &p1_pmd[0], &p1_pt[0], 0, &code_addr);

    // 准备用户模式栈帧
    pte123_t p1_pud_stack[512];
    pte123_t p1_pmd_stack[512];
    pte4_t   p1_pt_stack[512];
    memset(&p1_pud_stack, 0, sizeof(pte123_t) * 512);  // 清零栈PUD
    memset(&p1_pmd_stack, 0, sizeof(pte123_t) * 512);  // 清零栈PMD
    memset(&p1_pt_stack, 0, sizeof(pte123_t) * 512);   // 清零栈页表
    // 链接栈页表层级
    link_page_table(&p1_pgd[0], &p1_pud_stack[0], &p1_pmd_stack[0], &p1_pt_stack[0], 1, &stack_addr);

    // 加载代码到物理帧0
    char code[22][MAX_INSTRUCTION_CHAR] = {
        // 设置PID=0的指令序列
        "mov    $0x0,%rbx",     // 0x00400000
        // fork系统调用
        "mov    $0x39, %rax",   // 0x00400008
        "int    $0x80",         // 0x0040000f
        // 检查fork返回值以区分父进程和子进程
        "mov    %rax,%rbx",     // 0x00400011
        "cmpq   $0x0,%rbx",     // 0x00400014
        // 如果返回值不为0，则跳转到父进程代码
        "jne    $0x00400380",   // 0x00400018
        // 子进程循环：打印"child"
        "movq   $0x0a646c696863, %rbx",   // 0x00400180
        "pushq  %rbx",                    // 0x0040018a
        "movq   $1, %rax",                // 0x0040018b
        "movq   $1, %rdi",                // 0x00400192
        "movq   %rsp, %rsi",              // 0x00400199
        "movq   $6, %rdx",                // 0x004001a0
        "int    $0x80",                   // 0x004001a7
        "jmp    $0x00400200",             // 0x004001a9
        // 父进程循环：打印"parent"
        "movq   $0x000a746e65726170, %rbx", // 0x00400380
        "pushq  %rbx",                      // 0x0040038a
        "movq   $1, %rax",                  // 0x0040038b
        "movq   $1, %rdi",                  // 0x00400392
        "movq   %rsp, %rsi",                // 0x00400399
        "movq   $7, %rdx",                  // 0x004003a0
        "int    $0x80",                     // 0x004003a7
        "jmp    $0x00400400",               // 0x004003a9
    };
    // 将代码复制到物理内存帧0
    memcpy(
        (char *)(&pm[0]),  // 物理内存基址
        &code, sizeof(char) * 22 * MAX_INSTRUCTION_CHAR);  // 复制代码数据

    // 创建内核栈用于陷入内核
    kstack_t *stack_buf = aligned_alloc(KERNEL_STACK_SIZE, KERNEL_STACK_SIZE);  // 分配对齐的内核栈
    uint64_t p1_stack_bottom = (uint64_t)stack_buf;  // 栈底地址
    p1.kstack = stack_buf;                           // 设置进程内核栈
    p1.kstack->threadinfo.pcb = &p1;                 // 内核栈指向进程控制块

    // 运行p1进程
    tr_global_tss.ESP0 = p1_stack_bottom + KERNEL_STACK_SIZE;  // 设置TSS的ESP0（内核栈顶）

    cpu_controls.cr3 = p1.mm.pgd_paddr;  // 设置CR3寄存器为进程的PGD物理地址
    idt_init();                          // 初始化中断描述符表
    syscall_init();                      // 初始化系统调用

    // 执行指令，应触发页错误
    for (int i = 0; i < 100; ++i)  // 执行100条指令
    {
        instruction_cycle();  // 指令执行周期
    }

    printf(GREENSTR("Pass\n"));  // 测试通过
}
#endif

#ifdef USE_FORK_COW
// 测试写时复制（Copy-On-Write）的fork机制
static void TestFork_cow()
{
    printf("================\nTesting fork <Copy On Write> ...\n");

    // 初始化CPU寄存器和程序计数器
    cpu_reg.rsp = 0x7ffffffee0f0;  // 设置栈指针
    cpu_pc.rip = 0x00400000;      // 设置指令指针
    address_t code_addr = {.address_value = cpu_pc.rip};  // 代码地址
    address_t stack_addr = {.address_value = cpu_reg.rsp}; // 栈地址

    page_map_init();  // 初始化页映射系统

    // 创建进程控制块，用于触发页错误
    pcb_t p1;
    memset(&p1, 0, sizeof(pcb_t));  // 清零进程控制块
    p1.pid = 1;                     // 设置进程ID
    // 进程链表自循环，确保切换时仍为p1
    p1.next = &p1;
    p1.prev = &p1;

    // 准备虚拟内存区域，而非直接准备页表
    // 内存加载时会从虚拟内存区域构建页表
    vm_area_t vmas [2] = {
        // 代码段虚拟内存区域
        {
            .vma_start = 0x00400000,      // 起始地址
            .vma_end = 0x00401000,        // 结束地址
            .vma_mode.read = 1,           // 可读
            .vma_mode.write = 0,          // 不可写
            .vma_mode.execute = 1,        // 可执行
            .vma_mode.private = 1,        // 私有映射
            .filepath = "~/fork"          // 文件路径
        },
        // 栈虚拟内存区域
        {
            .vma_start = ((cpu_reg.rsp) >> 12) << 12,  // 栈起始（页对齐）
            .vma_end = (((cpu_reg.rsp) >> 12) + 1) << 12,  // 栈结束（下一页）
            .vma_mode.read = 1,           // 可读
            .vma_mode.write = 1,          // 可写
            .vma_mode.execute = 0,        // 不可执行
            .vma_mode.private = 1,        // 私有映射
            .filepath = "[stack]"         // 栈标识
        },
    };

    vma_add_area(&p1, &vmas[0]);  // 添加代码段VMA到进程
    vma_add_area(&p1, &vmas[1]);  // 添加栈段VMA到进程
    setup_pagetable_from_vma(&p1);  // 从VMA构建页表

    // 加载代码到物理帧
    char code[22][MAX_INSTRUCTION_CHAR] = {
        // 设置PID=0的指令序列
        "mov    $0x0,%rbx",     // 0x00400000
        // fork系统调用
        "mov    $0x39, %rax",   // 0x00400008
        "int    $0x80",         // 0x0040000f
        // 检查fork返回值以区分父进程和子进程
        "mov    %rax,%rbx",     // 0x00400011
        "cmpq   $0x0,%rbx",     // 0x00400014
        // 如果返回值不为0，则跳转到父进程代码
        "jne    $0x00400380",   // 0x00400018
        // 子进程循环：打印"child"
        "movq   $0x0a646c696863, %rbx",   // 0x00400180
        "pushq  %rbx",                    // 0x0040018a
        "movq   $1, %rax",                // 0x0040018b
        "movq   $1, %rdi",                // 0x00400192
        "movq   %rsp, %rsi",              // 0x00400199
        "movq   $6, %rdx",                // 0x004001a0
        "int    $0x80",                   // 0x004001a7
        "jmp    $0x00400200",             // 0x004001a9
        // 父进程循环：打印"parent"
        "movq   $0x000a746e65726170, %rbx", // 0x00400380
        "pushq  %rbx",                      // 0x0040038a
        "movq   $1, %rax",                  // 0x0040038b
        "movq   $1, %rdi",                  // 0x00400392
        "movq   %rsp, %rsi",                // 0x00400399
        "movq   $7, %rdx",                  // 0x004003a0
        "int    $0x80",                     // 0x004003a7
        "jmp    $0x00400400",               // 0x004003a9
    };

    // 获取代码页的物理页号
    uint64_t code_ppn = (uint64_t)(((pte4_t *)get_pagetableentry(p1.mm.pgd, &code_addr, 4, 0))->ppn);
    // 将代码复制到对应的物理内存帧
    memcpy(
        (char *)(&pm[code_ppn]),  // 物理内存中代码页的位置
        &code, sizeof(char) * 22 * MAX_INSTRUCTION_CHAR);  // 复制代码数据

    // 创建内核栈用于陷入内核
    kstack_t *stack_buf = aligned_alloc(KERNEL_STACK_SIZE, KERNEL_STACK_SIZE);  // 分配对齐的内核栈
    uint64_t p1_stack_bottom = (uint64_t)stack_buf;  // 栈底地址
    p1.kstack = stack_buf;                           // 设置进程内核栈
    p1.kstack->threadinfo.pcb = &p1;                 // 内核栈指向进程控制块

    // 运行p1进程
    tr_global_tss.ESP0 = p1_stack_bottom + KERNEL_STACK_SIZE;  // 设置TSS的ESP0（内核栈顶）

    cpu_controls.cr3 = p1.mm.pgd_paddr;  // 设置CR3寄存器为进程的PGD物理地址
    idt_init();                          // 初始化中断描述符表
    syscall_init();                      // 初始化系统调用

    // 执行指令，应触发页错误
    for (int i = 0; i < 100; ++i)  // 执行100条指令
    {
        instruction_cycle();  // 指令执行周期
    }

    printf(GREENSTR("Pass\n"));  // 测试通过
}
#endif

int main()
{
#if defined(USE_FORK_NAIVE_COPY)
    TestFork_naive();  // 执行传统fork复制测试
#elif defined(USE_FORK_COW)
    TestFork_cow();    // 执行写时复制fork测试
#endif
    return 0;  // 程序结束
}
