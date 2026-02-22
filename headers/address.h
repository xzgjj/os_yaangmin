

// include guards to prevent double declaration of any identifiers 
// such as types, enums and static variables
// 地址相关定义的头文件
// 使用包含守卫防止重复包含导致的重复定义问题
#ifndef ADDRESS_GUARD
#define ADDRESS_GUARD

#include <stdint.h>  // 包含标准整数类型定义

#ifndef CACHE_SIMULATION_VERIFICATION
/* 用于缓存模拟器验证时使用的宏定义
   如果没有外部定义，则使用这里的默认值
 */
#define SRAM_CACHE_INDEX_LENGTH (6)     // SRAM缓存索引位宽：6位
#define SRAM_CACHE_OFFSET_LENGTH (6)    // SRAM缓存偏移量位宽：6位
#define SRAM_CACHE_TAG_LENGTH (4)       // SRAM缓存标签位宽：4位
#endif

// 物理内存相关位宽定义
#define PHYSICAL_PAGE_OFFSET_LENGTH (12)  // 物理页内偏移量位宽：12位（4KB页）
#define PHYSICAL_PAGE_NUMBER_LENGTH (4)   // 物理页号位宽：4位
#define PHYSICAL_ADDRESS_LENGTH (16)      // 物理地址总位宽：16位

// 虚拟内存相关位宽定义
#define VIRTUAL_PAGE_OFFSET_LENGTH (12)   // 虚拟页内偏移量位宽：12位（4KB页）
#define VIRTUAL_PAGE_NUMBER_LENGTH (9)    // 虚拟页号位宽：9位（4级页表，每级9位，共36位）
#define VIRTUAL_ADDRESS_LENGTH (48)       // 虚拟地址总位宽：48位

// TLB（转换后备缓冲器）相关位宽定义
#define TLB_CACHE_OFFSET_LENGTH (12)      // TLB偏移量位宽：12位
#define TLB_CACHE_INDEX_LENGTH (4)        // TLB索引位宽：4位（16项）
#define TLB_CACHE_TAG_LENGTH (32)         // TLB标签位宽：32位

/*
地址布局示意图：
+--------+--------+--------+--------+---------------+
|  VPN1  |  VPN2  |  VPN3  |  VPN4  |               |
+--------+--------+--------+-+------+      VPO      |
|    TLBT                    | TLBI |               |
+---------------+------------+------+---------------+
                |        PPN        |      PPO      |
                +-------------------+--------+------+
                |        CT         |   CI   |  CO  |
                +-------------------+--------+------+
说明：VPN=虚拟页号，VPO=虚拟页偏移，TLBT=TLB标签，TLBI=TLB索引
      PPN=物理页号，PPO=物理页偏移，CT=缓存标签，CI=缓存索引，CO=缓存偏移
*/

// 地址联合体定义，允许以不同方式解释同一地址值
typedef union
{
    uint64_t address_value;  // 地址的原始64位值

    // 物理地址解析（16位）
    struct
    {
        union
        {
            uint64_t paddr_value : PHYSICAL_ADDRESS_LENGTH;  // 物理地址值
            struct
            {
                uint64_t ppo : PHYSICAL_PAGE_OFFSET_LENGTH;  // 物理页偏移
                uint64_t ppn : PHYSICAL_PAGE_NUMBER_LENGTH;  // 物理页号
            };
        };
    };

    // SRAM缓存地址解析
    struct
    {
        uint64_t co : SRAM_CACHE_OFFSET_LENGTH;  // 缓存偏移
        uint64_t ci : SRAM_CACHE_INDEX_LENGTH;   // 缓存索引
        uint64_t ct : SRAM_CACHE_TAG_LENGTH;     // 缓存标签
    };

    // 虚拟地址解析（48位）
    struct
    {
        union
        {
            uint64_t vaddr_value : VIRTUAL_ADDRESS_LENGTH;  // 虚拟地址值
            struct
            {
                uint64_t vpo  : VIRTUAL_PAGE_OFFSET_LENGTH;  // 虚拟页偏移
                uint64_t vpn4 : VIRTUAL_PAGE_NUMBER_LENGTH;  // 第4级虚拟页号
                uint64_t vpn3 : VIRTUAL_PAGE_NUMBER_LENGTH;  // 第3级虚拟页号
                uint64_t vpn2 : VIRTUAL_PAGE_NUMBER_LENGTH;  
                uint64_t vpn1 : VIRTUAL_PAGE_NUMBER_LENGTH;  
            };
        };
    };

    // TLB缓存地址解析
    struct
    {
        uint64_t tlbo : TLB_CACHE_OFFSET_LENGTH;   // TLB偏移（虚拟页偏移）
        uint64_t tlbi : TLB_CACHE_INDEX_LENGTH;    // TLB集合索引
        uint64_t tlbt : TLB_CACHE_TAG_LENGTH;      // TLB行标签
    };
} address_t;

#endif  // ADDRESS_GUARD