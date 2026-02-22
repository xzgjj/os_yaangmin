/* BCST - Introduction to Computer Systems
 * Author:      yangminz@outlook.com
 * Github:      https://github.com/yangminz/bcst_csapp
 * Bilibili:    https://space.bilibili.com/4564101
 * Zhihu:       https://www.zhihu.com/people/zhao-yang-min
 * This project (code repository and videos) is exclusively owned by yangminz 
 * and shall not be used for commercial and profitting purpose 
 * without yangminz's permission.
 */

#include "headers/address.h"
#include "headers/memory.h"
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

#ifdef CACHE_SIMULATION_VERIFICATION
/*
    用于正确性验证监控：
    cache_hit_count - 缓存命中次数
    cache_miss_count - 缓存未命中次数
    cache_evict_count - 缓存行驱逐次数
    dirty_bytes_in_cache_count - 缓存中脏字节数
    dirty_bytes_evicted_count - 被驱逐的脏字节数
 */

int cache_hit_count = 0;        // 缓存命中计数
int cache_miss_count = 0;       // 缓存未命中计数
int cache_evict_count = 0;      // 缓存驱逐计数
int dirty_bytes_in_cache_count = 0;    // 缓存中脏字节计数
int dirty_bytes_evicted_count = 0;     // 被驱逐的脏字节计数

// 供Python脚本读取
char trace_buf[20];            // 跟踪缓冲区
char *trace_ptr = (char *)&trace_buf;  // 跟踪缓冲区指针
#else
#define NUM_CACHE_LINE_PER_SET (8)    // 每个缓存组中的缓存行数
#endif

// 写回和写分配策略
typedef enum
{
    CACHE_LINE_INVALID,    // 缓存行无效
    CACHE_LINE_CLEAN,      // 缓存行干净（在MESI协议中对应E、S状态）
    CACHE_LINE_DIRTY       // 缓存行脏
} sram_cacheline_state_t;   // 缓存行状态类型

typedef struct 
{
    sram_cacheline_state_t state;  // 缓存行状态
    int time;                      // 用于LRU替换策略的时间戳
    uint64_t tag;                  // 标签位
    uint8_t block[(1 << SRAM_CACHE_OFFSET_LENGTH)];  // 数据块
} sram_cacheline_t;                // 缓存行结构

typedef struct
{
    sram_cacheline_t lines[NUM_CACHE_LINE_PER_SET];  // 缓存组中的缓存行数组
} sram_cacheset_t;               // 缓存组结构

typedef struct
{
    sram_cacheset_t sets[(1 << SRAM_CACHE_INDEX_LENGTH)];  // 所有缓存组
} sram_cache_t;                 // 缓存结构

static sram_cache_t cache;      // 静态缓存实例

// 缓存读取函数
uint8_t sram_cache_read(uint64_t paddr_value)
{
    address_t paddr = {
        .paddr_value = paddr_value,
    };

    sram_cacheset_t *set = &cache.sets[paddr.ci];  // 根据索引找到对应的缓存组

    // 1 更新LRU时间，寻找驱逐候选行和无效行
    sram_cacheline_t *victim = NULL;   // 驱逐候选行（LRU）
    sram_cacheline_t *invalid = NULL;  // 无效行
    int max_time = -1;

    for (int i = 0; i < NUM_CACHE_LINE_PER_SET; ++ i) //1
    {
        sram_cacheline_t *line = &(set->lines[i]);

        line->time ++;  // 增加时间戳
        if (max_time < line->time) //2 每次写一个cacheline
        {
            // 根据LRU策略选择驱逐候选行（当所有行都有效时替换）
            victim = line;
            max_time = line->time;
        }

        if (line->state == CACHE_LINE_INVALID)
        {
            // 存在一个无效行作为缓存未命中的候选
            invalid = line;
        }
    }

    // 尝试缓存命中
    for (int i = 0; i < NUM_CACHE_LINE_PER_SET; ++ i)
    {
        sram_cacheline_t *line = &(set->lines[i]);

        if (line->state != CACHE_LINE_INVALID && line->tag == paddr.ct)
        {
#ifdef CACHE_SIMULATION_VERIFICATION
            sprintf(trace_buf, "hit");  // 记录命中
            cache_hit_count ++;         // 命中计数增加
#endif

            // 缓存命中  更新LRU时间            
            line->time = 0;

            // 找到对应的字节
            return line->block[paddr.co];
        }
    }

#ifdef CACHE_SIMULATION_VERIFICATION
    // 缓存未命中：从内存加载
    sprintf(trace_buf, "miss");
    cache_miss_count ++;
#endif

    // 尝试找到一个空闲缓存行
    if (invalid != NULL)
    {
#ifndef CACHE_SIMULATION_VERIFICATION
        // 从DRAM加载数据到这个无效缓存行
        bus_read_cacheline(paddr.paddr_value, &(invalid->block));
#endif
        // 更新缓存行状态
        invalid->state = CACHE_LINE_CLEAN;      
        invalid->time = 0; // 更新LRU        
        invalid->tag = paddr.ct;// 更新标签

        return invalid->block[paddr.co];
    }

    // 没有空闲缓存行，使用LRU策略
    assert(victim != NULL);

    if (victim->state == CACHE_LINE_DIRTY)
    {
#ifndef CACHE_SIMULATION_VERIFICATION
        // 将脏行写回DRAM
        bus_write_cacheline(paddr.paddr_value, victim);
#else
        dirty_bytes_evicted_count   += (1 << SRAM_CACHE_OFFSET_LENGTH);
        dirty_bytes_in_cache_count  -= (1 << SRAM_CACHE_OFFSET_LENGTH);
#endif
    }
#ifdef CACHE_SIMULATION_VERIFICATION
    // 如果是CACHE_LINE_CLEAN，直接丢弃这个victim
    sprintf(trace_buf, "miss eviction");
    cache_evict_count ++;
#endif

    // 更新状态
    victim->state = CACHE_LINE_INVALID;

#ifndef CACHE_SIMULATION_VERIFICATION
    // 从DRAM读取
    // 从DRAM加载数据到这个无效缓存行
    bus_read_cacheline(paddr.paddr_value, &(victim->block));
#endif

    // 更新缓存行状态
    victim->state = CACHE_LINE_CLEAN;  
    victim->time = 0;// 更新LR   
    victim->tag = paddr.ct;// 更新标签

    return victim->block[paddr.co];
}

// 缓存写入函数
void sram_cache_write(uint64_t paddr_value, uint8_t data)
{
    address_t paddr = {
        .paddr_value = paddr_value,
    };

    sram_cacheset_t *set = &(cache.sets[paddr.ci]);

    // 更新LRU时间，寻找驱逐候选行和无效行（用于写分配）
    sram_cacheline_t *victim = NULL;
    sram_cacheline_t *invalid = NULL;   // 用于写分配
    int max_time = -1;

    for (int i = 0; i < NUM_CACHE_LINE_PER_SET; ++ i)
    {
        sram_cacheline_t *line = &(set->lines[i]);
        line->time ++;

        if (max_time < line->time)
        {
            // 根据LRU策略选择驱逐候选行（当所有行都有效时替换）
            victim = line;
            max_time = line->time;
        }

        if (line->state == CACHE_LINE_INVALID)
        {
            // 存在一个无效行作为缓存未命中的候选
            invalid = line;
        }
    }

    // 尝试缓存命中
    for (int i = 0; i < NUM_CACHE_LINE_PER_SET; ++ i)
    {
        sram_cacheline_t *line = &(set->lines[i]);

        if (line->state != CACHE_LINE_INVALID && line->tag == paddr.ct)
        {
#ifdef CACHE_SIMULATION_VERIFICATION
            // 缓存命中
            sprintf(trace_buf, "hit");
            cache_hit_count ++;

            if (line->state == CACHE_LINE_CLEAN)
            {
                dirty_bytes_in_cache_count += (1 << SRAM_CACHE_OFFSET_LENGTH);
            }
#endif
           
            line->time = 0; // 更新LRU时间
            // 找到对应的字节并写入数据
            line->block[paddr.co] = data;           
            line->state = CACHE_LINE_DIRTY;// 更新状态为脏

            return;
        }
    }

#ifdef CACHE_SIMULATION_VERIFICATION
    // 缓存未命中：从内存加载
    sprintf(trace_buf, "miss");
    cache_miss_count ++;
#endif

    // 写分配策略
    // 尝试找到一个空闲缓存行
    if (invalid != NULL)
    {
#ifndef CACHE_SIMULATION_VERIFICATION
        // 从DRAM加载数据到这个无效缓存行
        bus_read_cacheline(paddr.paddr_value, &(invalid->block));
#else
        dirty_bytes_in_cache_count += (1 << SRAM_CACHE_OFFSET_LENGTH);
#endif

        // 更新缓存行状态为脏
        invalid->state = CACHE_LINE_DIRTY;       
        invalid->time = 0;  // 更新LRU       
        invalid->tag = paddr.ct; // 更新标签      
        invalid->block[paddr.co] = data;  // 写入数据

        return;
    }
   
    assert(victim != NULL);// 没有空闲缓存行，使用LRU策略

    if (victim->state == CACHE_LINE_DIRTY)
    {
#ifndef CACHE_SIMULATION_VERIFICATION
        // 将脏行写回DRAM
        bus_write_cacheline(paddr.paddr_value, victim);
#else
        dirty_bytes_evicted_count   += (1 << SRAM_CACHE_OFFSET_LENGTH);
        dirty_bytes_in_cache_count  -= (1 << SRAM_CACHE_OFFSET_LENGTH);
#endif
    }

#ifdef CACHE_SIMULATION_VERIFICATION
    // 如果是CACHE_LINE_CLEAN，直接丢弃这个victim
    sprintf(trace_buf, "miss eviction");
    cache_evict_count ++;
    dirty_bytes_in_cache_count += (1 << SRAM_CACHE_OFFSET_LENGTH);
#endif   
    victim->state = CACHE_LINE_INVALID;  // 更新状态

#ifndef CACHE_SIMULATION_VERIFICATION
    // 从DRAM读取
    // 写分配：从DRAM加载数据到这个无效缓存行
    bus_read_cacheline(paddr.paddr_value, &(victim->block));
#endif

    // 更新缓存行状态为脏
    victim->state = CACHE_LINE_DIRTY;   
    victim->time = 0;// 更新LRU    
    victim->tag = paddr.ct; // 更新标签
    victim->block[paddr.co] = data;
}

#ifdef CACHE_SIMULATION_VERIFICATION
// 打印缓存状态的函数（用于验证）
void print_cache()
{
    for (int i = 0; i < (1 << SRAM_CACHE_INDEX_LENGTH); ++ i)
    {
        printf("set %x: [ ", i);

        sram_cacheset_t set = cache.sets[i];

        for (int j = 0; j < NUM_CACHE_LINE_PER_SET; ++ j)
        {
            sram_cacheline_t line = set.lines[j];

            char state;
            switch (line.state)
            {
            case CACHE_LINE_CLEAN:
                state = 'c';
                break;
            case CACHE_LINE_DIRTY:
                state = 'd';
                break;
            case CACHE_LINE_INVALID:
                state = 'i';
                break;            
            default:
                state = 'u';
                break;
            }

            printf("(%" PRIx64 ": %c, %d), ", line.tag, state, line.time);
        }

        printf("\b\b ]\n");
    }
}
#endif