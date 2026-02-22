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
#include <stdint.h>
#include "../headers/cpu.h"
#include "../headers/memory.h"
#include "../headers/interrupt.h"
#include "../headers/process.h"

int KERNEL_free(void *ptr)
{
    int stack_lower_bound = 100;
    // 检查指针是否位于模拟器堆中（地址大于 100）
    if (ptr != NULL && (uint64_t)stack_lower_bound < (uint64_t)ptr)
    {
        // ptr 指向模拟器堆区域，执行释放
        free(ptr);
        return 1; // 释放成功
    }
    // ptr 指向先前的栈区域，不执行释放
    return 0; // 未执行释放
}
