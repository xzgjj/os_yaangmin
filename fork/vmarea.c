/* 
虚拟内存区域 (VMA) 管理
 */

#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../headers/cpu.h"
#include "../headers/process.h"
#include "../headers/interrupt.h"
#include "../headers/algorithm.h"
#include "../headers/address.h"

int allocate_physicalframe(pte4_t *pte);

// VMA链表接口的实现
static uint64_t construct_vma_node()  // 创建VMA节点
{
    vm_area_t *vma = KERNEL_malloc(sizeof(vm_area_t));  // 分配内存
    vma->filepath[0] = '\0';  // 初始化文件路径为空
    vma->next = vma;  // 循环链表初始化
    vma->prev = vma;  // 循环链表初始化
    vma->vma_start = 0;  // 起始地址清零
    vma->vma_end = 0;  // 结束地址清零
    vma->mode_value = 0;  // 模式值清零

    return (uint64_t)vma;
}

static int destruct_vma_node(uint64_t vma_addr)  // 销毁VMA节点
{
    vm_area_t *vma = (vm_area_t *)vma_addr;
    KERNEL_free(vma); // 释放内存
    return 0;
}

static int is_null_vma_node(uint64_t vma_addr)  // 判断VMA节点是否为空
{
    return vma_addr == (uint64_t)NULL; // 比较地址是否为空
}

static int compare_vma_nodes(uint64_t a, uint64_t b)  // 比较两个VMA节点
{
    vm_area_t *vma = (vm_area_t *)a;  // 转换第一个节点
    vm_area_t *vmb = (vm_area_t *)b;  // 转换第二个节点

    int same = (strcmp(vma->filepath, vmb->filepath) == 0);  // 比较文件路径
    same = same && (vma->vma_start == vmb->vma_start);  // 比较起始地址
    same = same && (vma->vma_end == vmb->vma_end);  // 比较结束地址
    same = same && (vma->mode_value == vmb->mode_value);  // 比较模式值
    return same;  // 返回比较结果
}

static uint64_t get_prev_vma(uint64_t vma_addr)  // 获取前一个VMA节点
{
    vm_area_t *vma = (vm_area_t *)vma_addr;
    if (vma != NULL)  // 检查空指针
    {
        return (uint64_t)vma->prev;
    }

    return (uint64_t)NULL;
}

static int set_prev_vma(uint64_t vma_addr, uint64_t vma_prev_addr)  // 设置前一个VMA节点
{
    vm_area_t *vma = (vm_area_t *)vma_addr; // 类型转换
    if (vma != NULL)  // 检查空指针
    {
        vma->prev = (vm_area_t *)vma_prev_addr; // 设置前驱节点
        return 1;
    }

    return 0;
}

static uint64_t get_next_vma(uint64_t vma_addr)  // 获取下一个VMA节点
{
    vm_area_t *vma = (vm_area_t *)vma_addr;
    if (vma != NULL)  // 检查空指针
    {
        return (uint64_t)vma->next;
    }

    return (uint64_t)NULL;
}

static int set_next_vma(uint64_t vma_addr, uint64_t vma_next_addr)  // 设置下一个VMA节点
{
    vm_area_t *vma = (vm_area_t *)vma_addr;
    if (vma != NULL)  // 检查空指针
    {
        vma->next = (vm_area_t *)vma_next_addr;
        return 1;
    }

    return 0;
}

static uint64_t get_vma_value(uint64_t vma_addr)  // 获取VMA节点值（未使用）
{
    // 绕过此函数
    return 0;
}

static int set_vma_value(uint64_t vma_addr, uint64_t vma_value)  // 设置VMA节点值（未使用）
{
    // 绕过此函数
    return 1;
}

// 填充接口
static linkedlist_node_interface vma_interface = {
    .construct_node = construct_vma_node,  // 创建节点函数
    .destruct_node = destruct_vma_node,  // 销毁节点函数
    .is_null_node = is_null_vma_node,  // 判断空节点函数
    .compare_nodes = compare_vma_nodes,  // 比较节点函数
    .get_node_prev = get_prev_vma,  // 获取前驱节点函数
    .set_node_prev = set_prev_vma,  // 设置前驱节点函数
    .get_node_next = get_next_vma,  // 获取后继节点函数
    .set_node_next = set_next_vma,  // 设置后继节点函数
    .get_node_value = get_vma_value,  // 获取节点值函数
    .set_node_value = set_vma_value   // 设置节点值函数
};

static int vmalist_update_head(linkedlist_internal_t *this, uint64_t new_head)  // 更新VMA链表头
{
    assert(this != NULL);

    if (this->count == 0)  // 空链表初始化
    {
        this->count = 1;
    }
    this->head = new_head;
    return 1;
}

static int can_vmas_merge(vm_area_t *prev, vm_area_t *next)  // 判断两个VMA是否可合并
{
    assert(prev != NULL && next != NULL);  // 断言两个节点非空
    assert(prev->vma_start < next->vma_start);  // 断言前一个的起始小于后一个的起始
    assert(prev->vma_end <= next->vma_start);  // 断言前一个的结束不大于后一个的起始
    return strcmp(prev->filepath, next->filepath) == 0 &&  // 文件路径相同
        prev->mode_value == next->mode_value &&  // 模式值相同
        prev->vma_end == next->vma_start;  // 前一个的结束等于后一个的起始（连续）
}

static void check_vm_areas(pcb_t *proc)  // 检查VMA区域的有效性
{
    assert(proc != NULL);
    if (proc->mm.vma.count <= 0)
    {
        return;
    }
    // 通常第一个区域是.text代码区
    vm_area_t *head = (vm_area_t *)proc->mm.vma.head;
    vm_area_t *prev = head;
    vm_area_t *next = head->next;
    
    assert((prev->vma_start % PAGE_SIZE) == 0);  // 检查页对齐
    assert((prev->vma_end % PAGE_SIZE) == 0);    // 检查页对齐
    assert(prev->vma_start < prev->vma_end);     // 检查起始小于结束
    assert((prev->vma_end - prev->vma_start) % PAGE_SIZE == 0);  // 检查大小为页的倍数

    for (int i = 1; i < proc->mm.vma.count; ++ i)  // 1 遍历所有VMA区域
    {
        if (strcmp(prev->filepath, next->filepath) == 0 && //文件相同且读写权限不相同
            prev->mode_value == next->mode_value)
        {
            assert(prev->vma_end < next->vma_start);  // 同文件区域不重叠
        }
        else
        {
            assert(prev->vma_end <= next->vma_start);  // 不同文件区域可相邻
        }

        assert((next->vma_start % PAGE_SIZE) == 0);    // 检查页对齐
        assert((next->vma_end % PAGE_SIZE) == 0);      // 检查页对齐
        assert(next->vma_start < next->vma_end);       // 检查起始小于结束
        assert((next->vma_end - next->vma_start) % PAGE_SIZE == 0);  // 检查大小为页的倍数

        prev = next;
        next = next->next;
    }
}

// 暴露的接口
// TODO: 实现不佳，可能需要重构
int vma_add_area(pcb_t *proc, vm_area_t *area)  // 向进程添加VMA区域
{
    assert(proc != NULL);

#ifdef VMA_DEBUG
    if (proc->mm.vma.count > 0)
    {
        check_vm_areas(proc);  // 调试模式下检查VMA
    }
#endif
    
    // 需要按顺序插入节点
    proc->mm.vma.update_head = vmalist_update_head;

    if (proc->mm.vma.count == 0)  // 空链表直接插入
    {
        linkedlist_internal_insert(&(proc->mm.vma),
            &vma_interface, (uint64_t)area);
        return 1;
    }
    else
    {
        // 搜索节点并在适当位置插入
        vm_area_t *head = (vm_area_t *)proc->mm.vma.head;
        assert(area->vma_start != head->vma_start);
            
        // 寻找正确的VMA位置
        vm_area_t *p = head;
        vm_area_t *tail = head;
        int count = proc->mm.vma.count;

        // 1 注意VMA应该是排序的
        for (int i = 0; i < count; ++ i)  // 遍历查找插入位置
        {
            if (area->vma_start < p->vma_start)  //2 找到插入位置
            {
                // 检查VMA和p是否可以合并
                if (can_vmas_merge(area, p) == 1)  // 4 尝试向前合并
                {
                    // 只需扩展p到area的范围
                    p->vma_start = area->vma_start;
                    return 1;
                }
                else  // 不能合并，插入新节点
                {
                    linkedlist_internal_insert_before(&(proc->mm.vma),
                        &vma_interface, (uint64_t)p, (uint64_t)area);
                    return 1;
                }
            }

            tail = p;
            p = p->next;  // 移动到下一个节点
        }

        // 链表末尾的起始地址 < vma起始地址
        if (can_vmas_merge(tail, area) == 1)  // 尝试向后合并
        {
            tail->vma_end = area->vma_end;
            return 1;
        }
        else  // 不能合并，插入到末尾
        {
            linkedlist_internal_insert_after(&(proc->mm.vma),
                &vma_interface, (uint64_t)tail, (uint64_t)area);
            return 1;
        }
    }

    return 0;
}

static pte4_t *create_pagetable(pte123_t *pt, uint64_t *vpns, int level)  // 创建页表项
{
    assert(pt != NULL);

    if (level == 4)  // 到达第四级页表
    {
        pte4_t *pte4 = (pte4_t *)(&pt[vpns[3]]);
        return pte4;
    }

    pte123_t *pte = &(pt[vpns[level - 1]]);
    if (pte->present == 1)  // 页表项已存在
    {
        // 命中，无需为下一级页表分配内存
        uint64_t pt_next = pte->paddr;
        pte->paddr = (uint64_t)pt_next;
        return create_pagetable((pte123_t *)pt_next, vpns, level + 1);  // 递归创建下一级
    }
    else  // 页表项不存在
    {
        pte123_t *newpt_next = KERNEL_malloc(PAGE_TABLE_ENTRY_NUM * sizeof(pte123_t));
        if (newpt_next == NULL)
        {
            return NULL;
        }
        memset(newpt_next, 0, PAGE_TABLE_ENTRY_NUM * sizeof(pte123_t));
        pte->present = 1;
        pte->paddr = (uint64_t)newpt_next;
        return create_pagetable(newpt_next, vpns, level + 1);  // 递归创建下一级
    }

    return NULL;
}

// 此函数应在从可执行文件加载内存时调用
void setup_pagetable_from_vma(pcb_t *proc)  // 从VMA设置页表
{
    // 需要按顺序插入节点
    assert(proc != NULL);

#ifdef VMA_DEBUG
    check_vm_areas(proc);  // 调试模式下检查VMA
#endif

    if (proc->mm.pgd == NULL)  // 页全局目录为空则分配
    {
        proc->mm.pgd = KERNEL_malloc(PAGE_TABLE_ENTRY_NUM * sizeof(pte123_t));
        if (proc->mm.pgd == NULL)
        {
            return;
        }
        memset(proc->mm.pgd, 0, PAGE_TABLE_ENTRY_NUM * sizeof(pte123_t));
    }

    vm_area_t *a = (vm_area_t *)(proc->mm.vma.head);
    for (int i = 0; i < proc->mm.vma.count; ++ i)  // 遍历所有VMA区域
    {
        uint64_t readonly = (a->vma_mode.read == 1) && (a->vma_mode.write == 0);  // 判断只读权限

        uint64_t page_num = (a->vma_end - a->vma_start) / PAGE_SIZE;  // 计算页数

        for (int j = 0; j < page_num; ++ j)  // 为每个页创建页表项
        {
            uint64_t vpn1234 = a->vma_start + j * PAGE_SIZE;
            assert((vpn1234 % PAGE_SIZE) == 0);  // 检查页对齐

            address_t vaddr = {.address_value = vpn1234};
            uint64_t vpns[4] = {vaddr.vpn1, vaddr.vpn2, vaddr.vpn3, vaddr.vpn4};

            pte4_t *pte4 = create_pagetable(proc->mm.pgd, vpns, 1);  // 创建页表项
            pte4->present = 1;
            pte4->readonly = readonly;
            allocate_physicalframe(pte4);  // 分配物理帧
        }

        // 移动到下一个区域
        a = a->next;
    }
}

// 实际上，此函数应通过红黑树实现
vm_area_t *search_vma_vaddr(pcb_t *p, uint64_t vaddr)  // 按虚拟地址搜索VMA
{
    assert(p != NULL);

    vm_area_t *a = (vm_area_t *)(p->mm.vma.head);
    for (size_t i = 0; i < p->mm.vma.count; i++)  // 线性搜索VMA
    {
        if (a->vma_start <= vaddr && vaddr < a->vma_end)  // 地址在VMA范围内
        {
            return a;
        }
        a = a->next;  // 移动到下一个VMA
    }
    return NULL;
}
