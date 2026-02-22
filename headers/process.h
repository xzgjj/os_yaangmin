/* BCST - Introduction to Computer Systems
 * Author:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * This project (code repository and videos) is exclusively owned by yangminz 
 * and shall not be used for commercial and profitting purpose 
 * without yangminz's permission.
 */

#include <stdint.h>
#include <stdlib.h>
#include "headers/memory.h"
#include "headers/algorithm.h"

// 包含保护，防止PROCESS_GUARD相关标识符重复声明
#ifndef     PROCESS_GUARD
#define     PROCESS_GUARD

// 内核栈大小定义为8KB
#define     KERNEL_STACK_SIZE   (8192)

// 内核栈结构体
typedef union KERNEL_STACK_STRUCT
{
    uint8_t stack[KERNEL_STACK_SIZE];  // 栈空间
    struct
    {
        struct PROCESS_CONTROL_BLOCK_STRUCT *pcb;  // 指向进程控制块的指针
    } threadinfo;
} kstack_t;

// 进程上下文结构体（内核模式）
typedef struct STRUCT_PROCESS_CONTEXT
{
    // 注意：此处的寄存器和标志均为内核模式下的状态
    cpu_reg_t regs;    // CPU寄存器
    cpu_flags_t flags; // CPU标志
} context_t;

// 虚拟内存区域结构体
typedef struct VIRTUAL_MEMORY_AREA_STRUCT
{
    struct VIRTUAL_MEMORY_AREA_STRUCT *prev;  // 前驱节点
    struct VIRTUAL_MEMORY_AREA_STRUCT *next;  // 后继节点
    uint64_t vma_start;  // 虚拟内存起始地址
    uint64_t vma_end;    // 虚拟内存结束地址
    union
    {
        uint64_t mode_value;  // 访问权限值
        struct
        {
            uint64_t read:      1;  // 读权限
            uint64_t write:     1;  // 写权限
            uint64_t execute:   1;  // 执行权限
            uint64_t private:   1;  // 私有/共享标志
        } vma_mode;
    };

    // 实际需要inode，但未实现文件系统
    char filepath[128];  // 文件路径（占位）

    // 用于红黑树索引
    int rbt_color;  // 红黑树节点颜色
} vm_area_t;

// 进程控制块结构体
typedef struct PROCESS_CONTROL_BLOCK_STRUCT
{
    uint64_t pid;  // 进程ID

    struct
    {
        // 页全局目录（当前CR3寄存器中的值）
        union
        {
            uint64_t pgd_paddr;  // 物理地址
            pte123_t *pgd;       // 页表指针
        };

        // 虚拟内存区域链表
        linkedlist_internal_t vma;
    } mm;

    kstack_t *kstack;  // 内核栈指针

    // 进程上下文（保存在PCB中）
    context_t context;

    // PCB链表指针
    struct PROCESS_CONTROL_BLOCK_STRUCT *next;
    struct PROCESS_CONTROL_BLOCK_STRUCT *prev;
} pcb_t;

// 系统调用初始化
void syscall_init();

// 获取当前进程的PCB
pcb_t *get_current_pcb();

// 从VMA设置进程页表
void setup_pagetable_from_vma(pcb_t *proc);

// 向进程添加VMA区域
int vma_add_area(pcb_t *proc, vm_area_t *area);

#endif
