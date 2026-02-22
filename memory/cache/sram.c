//

#include "headers/address.h"
#include "headers/memory.h"
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#define NUM_CACHE_LINE_PER_SET (8)    // 每个缓存组中的缓存行数

// 写回和写分配策略：写三个状态
typedef enum{
    CACHE_LINE_INVALID,    // 缓存行无效
    CACHE_LINE_CLEAN,      // 缓存行干净（在MESI协议中对应E、S状态）
    CACHE_LINE_DIRTY       // 缓存行脏
} sram_cacheline_state_t;   // 缓存行状态类型

typedef struct
{
    sram_cacheline_state_t state;
    int time;
    uint64_t tag;
    uint8_t block[(1 << SRAM_CACHE_OFFSET_LENGTH)];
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
