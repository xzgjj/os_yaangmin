


// 
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
// 
//     http://www.apache.org/licenses/LICENSE-2.0
// 
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

/**
 * @file parallel_allocator.hpp
 * @brief 并行内存分配器实现
 * 
 * 提供多处理器环境下的线程安全内存分配，满足：
 * - 原子性：多处理器同时操作正确完成
 * - 无重叠：分配的内存块地址空间无重叠
 * - 8字节对齐：返回地址低3位为0
 * - 无内存泄漏：释放的内存可重用
 * - 错误处理：内存不足返回nullptr
 * 
 * 设计遵循IEC 61508/ISO 26262功能安全要求：
 * - 无未定义行为
 * - 完整的边界检查
 * - RAII资源管理
 * - 异常安全
 * - MISRA C++兼容
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <atomic>
#include <memory>
#include <vector>
#include <array>
#include <mutex>
#include <shared_mutex>
#include <optional>
#include <span>
#include <algorithm>
#include <memory_resource>
#include <new>
#include <cassert>
#include <cstring>


#ifdef _WIN32
    #define NOMINMAX
#endif


namespace parallel_allocator {

/**
 * @brief 内存块描述符
 * 
 * 跟踪已分配内存块的信息，位于内存块头部。
 * 符合8字节对齐要求。
 */
struct BlockDescriptor
{
    std::size_t size;          ///< 用户可用大小（字节）
    std::size_t actual_size;   ///< 实际分配大小（包含描述符）
    std::atomic<std::uint32_t> ref_count; ///< 引用计数，支持跨处理器释放
    std::uint32_t magic;       ///< 魔法数字，用于检测内存损坏
    std::uint64_t processor_id; ///< 分配处理器ID（用于调试）
    
    static constexpr std::uint32_t MAGIC_NUMBER = 0xDEADBEEF;
};

/**
 * @brief 内存池配置参数
 */
struct MemoryPoolConfig
{
    std::size_t initial_size = 64 * 1024 * 1024; ///< 初始大小（64MB）
    std::size_t max_size = 1 * 1024 * 1024 * 1024; ///< 最大大小（1GB）
    std::size_t alignment = 8; ///< 对齐要求
    std::size_t block_growth_factor = 2; ///< 内存不足时增长因子
    std::size_t max_blocks_per_bucket = 256; ///< 每个桶最大块数
};

/**
 * @brief 内存桶（大小类别）
 * 
 * 按内存块大小分类，相同大小的块放入同一桶中。
 */
class MemoryBucket
{
public:
    /**
     * @brief 构造函数
     * @param block_size 桶管理的块大小
     */
    explicit MemoryBucket(std::size_t block_size, std::size_t alignment = 8);
    
    /**
     * @brief 析构函数
     */
    ~MemoryBucket() noexcept;
    
    // 禁止拷贝，允许移动（用于vector扩容）
    MemoryBucket(const MemoryBucket&) = delete;
    MemoryBucket& operator=(const MemoryBucket&) = delete;
    MemoryBucket(MemoryBucket&& other) noexcept;
    MemoryBucket& operator=(MemoryBucket&& other) noexcept;
    
    /**
     * @brief 从桶中分配内存块
     * @return 分配的内存块指针，失败返回nullptr
     */
    void* allocate() noexcept;
    
    /**
     * @brief 释放内存块到桶中
     * @param block 要释放的内存块
     * @return 成功返回true，失败返回false
     */
    bool deallocate(void* block) noexcept;
    
    /**
     * @brief 获取桶管理的块大小
     * @return 块大小
     */
    std::size_t block_size() const noexcept
    {
        return block_size_;
    }
    
    /**
     * @brief 获取桶中可用块数
     * @return 可用块数量
     */
    std::size_t available_blocks() const noexcept;
    
private:
    /**
     * @brief 扩展桶的容量
     * @return 成功返回true，失败返回false
     */
    bool expand() noexcept;
    
    std::size_t block_size_; ///< 桶管理的块大小
    std::size_t alignment_;  ///< 内存对齐要求
    std::vector<void*> free_list_; ///< 空闲块列表
    mutable std::shared_mutex mutex_; ///< 读写锁保护空闲列表
    std::size_t total_blocks_ = 0; ///< 总分配块数
    std::size_t max_blocks_; ///< 最大块数限制
};

/**
 * @brief 并行内存分配器主类
 */
class ParallelAllocator final
{
public:
    /**
     * @brief 构造函数
     * @param config 内存池配置
     */
    explicit ParallelAllocator(const MemoryPoolConfig& config = MemoryPoolConfig{});
    
    /**
     * @brief 析构函数
     */
    ~ParallelAllocator() noexcept;
    
    // 禁止拷贝和移动
    ParallelAllocator(const ParallelAllocator&) = delete;
    ParallelAllocator& operator=(const ParallelAllocator&) = delete;
    ParallelAllocator(ParallelAllocator&&) = delete;
    ParallelAllocator& operator=(ParallelAllocator&&) = delete;
    
    /**
     * @brief 分配内存
     * @param size 请求的字节数
     * @param processor_id 处理器ID（用于调试）
     * @return 分配的内存指针，失败返回nullptr
     * 
     * @note 返回的内存保证8字节对齐，地址低3位为0
     */
    void* myalloc(std::size_t size, std::uint64_t processor_id = 0) noexcept;
    
    /**
     * @brief 释放内存
     * @param ptr 要释放的内存指针
     * @return 成功返回true，失败返回false
     */
    bool myfree(void* ptr) noexcept;
    
    /**
     * @brief 获取分配器统计信息
     */
    void get_stats(std::size_t& total_allocated,
                   std::size_t& total_used,
                   std::size_t& fragmentation) const noexcept;
    
    /**
     * @brief 检查内存分配器是否健康
     * @return 健康返回true，否则返回false
     */
    bool is_healthy() const noexcept;
    
    /**
     * @brief 验证内存块完整性
     * @param ptr 内存块指针
     * @return 完整返回true，损坏返回false
     */
    static bool validate_block(void* ptr) noexcept;
    
private:
    /**
     * @brief 根据请求大小选择桶索引
     * @param size 请求大小
     * @return 桶索引
     */
    std::size_t select_bucket(std::size_t size) const noexcept;
    
    /**
     * @brief 计算实际分配大小（包含描述符和对齐）
     * @param size 请求大小
     * @return 实际分配大小
     */
    std::size_t calculate_actual_size(std::size_t size) const noexcept;
    
    /**
     * @brief 从系统分配大内存块
     * @param size 请求大小
     * @return 分配的内存指针，失败返回nullptr
     */
    void* allocate_large_block(std::size_t size) noexcept;
    
    /**
     * @brief 释放大内存块
     * @param block 内存块指针
     * @return 成功返回true，失败返回false
     */
    bool deallocate_large_block(void* block) noexcept;
    
    /**
     * @brief 添加内存块到空闲列表
     * @param bucket_idx 桶索引
     * @param block 内存块
     */
    void add_block_to_freelist(std::size_t bucket_idx, void* block) noexcept;
    
    /**
     * @brief 初始化内存块描述符
     * @param block 内存块指针
     * @param size 用户请求大小
     * @param actual_size 实际大小
     * @param processor_id 处理器ID
     */
    static void init_block_descriptor(void* block,
                                      std::size_t size,
                                      std::size_t actual_size,
                                      std::uint64_t processor_id) noexcept;
    
    MemoryPoolConfig config_; ///< 配置参数
    std::vector<MemoryBucket> buckets_; ///< 内存桶数组
    std::vector<void*> large_blocks_; ///< 大内存块列表
    mutable std::shared_mutex large_blocks_mutex_; ///< 大内存块锁
    
    // 统计信息
    std::atomic<std::size_t> total_allocated_{0}; ///< 总分配内存
    std::atomic<std::size_t> total_used_{0}; ///< 总使用内存
    std::atomic<std::size_t> allocation_count_{0}; ///< 分配次数
    std::atomic<std::size_t> free_count_{0}; ///< 释放次数
};

/**
 * @brief 线程安全的全局分配器实例
 */
class GlobalAllocator
{
public:
    /**
     * @brief 获取全局分配器实例（线程安全单例）
     * @return 分配器引用
     */
    static ParallelAllocator& instance();
    
    /**
     * @brief 初始化全局分配器
     * @param config 配置参数
     * @note 必须在首次使用前调用
     */
    static void initialize(const MemoryPoolConfig& config = MemoryPoolConfig{});
    
    /**
     * @brief 销毁全局分配器
     */
    static void destroy() noexcept;
    
private:
    GlobalAllocator() = delete;
    ~GlobalAllocator() = delete;
    
    static std::unique_ptr<ParallelAllocator> allocator_; ///< 全局分配器实例
    static std::once_flag init_flag_; ///< 初始化标志
};

// C接口包装
extern "C" {
    /**
     * @brief C接口分配函数
     * @param size 请求字节数
     * @return 分配的内存指针，失败返回NULL
     */
    void* parallel_malloc(std::size_t size);
    
    /**
     * @brief C接口释放函数
     * @param ptr 要释放的内存指针
     */
    void parallel_free(void* ptr);
}

} // namespace parallel_allocator
