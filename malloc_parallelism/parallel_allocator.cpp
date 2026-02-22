


#include "parallel_allocator.hpp"
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <limits>
#include <iostream>
#include <algorithm>
#include <mutex>
#include <shared_mutex>
#include <iostream>

// 跨平台兼容性处理
#ifdef _WIN32
    #include <windows.h>
    #define ALIGNED_ALLOC(size, alignment) _aligned_malloc(size, alignment)
    #define ALIGNED_FREE(ptr) _aligned_free(ptr)
    #define FREE(ptr) free(ptr)
#else
    #include <sys/mman.h>
    #include <unistd.h>
    #include <fcntl.h>
    #define ALIGNED_ALLOC(size, alignment) aligned_alloc(alignment, size)
    #define ALIGNED_FREE(ptr) free(ptr)
    #define FREE(ptr) free(ptr)
#endif

#ifdef _WIN32
    #define NOMINMAX
#endif

namespace parallel_allocator {

// MemoryBucket 实现

MemoryBucket::MemoryBucket(std::size_t block_size, std::size_t alignment)
    : block_size_((std::max)(block_size, alignof(std::max_align_t)))
    , alignment_(alignment)
    , max_blocks_(256) // 默认最大256个块
{
    // 确保块大小是8字节对齐
    if (block_size_ % 8 != 0)
    {
        block_size_ = ((block_size_ + 7) / 8) * 8;
    }
    
    // 确保对齐是有效的
    if (alignment_ < 8)
    {
        alignment_ = 8;
    }
}

MemoryBucket::~MemoryBucket() noexcept
{
    std::unique_lock lock(mutex_);

    // 释放所有块
    for (void* block : free_list_)
    {
#ifdef _WIN32
        ::free(block);
#else
        ::free(block);
#endif
    }
    free_list_.clear();
    total_blocks_ = 0;
}

MemoryBucket::MemoryBucket(MemoryBucket&& other) noexcept
    : block_size_(other.block_size_)
    , alignment_(other.alignment_)
    , free_list_()
    , total_blocks_(0)
    , max_blocks_(other.max_blocks_)
{
    std::unique_lock lock(other.mutex_);
    free_list_ = std::move(other.free_list_);
    total_blocks_ = other.total_blocks_;
    other.total_blocks_ = 0;
}

MemoryBucket& MemoryBucket::operator=(MemoryBucket&& other) noexcept
{
    if (this == &other)
    {
        return *this;
    }

    std::scoped_lock lock(mutex_, other.mutex_);
    block_size_ = other.block_size_;
    alignment_ = other.alignment_;
    free_list_ = std::move(other.free_list_);
    total_blocks_ = other.total_blocks_;
    max_blocks_ = other.max_blocks_;
    other.total_blocks_ = 0;
    return *this;
}

void* MemoryBucket::allocate() noexcept
{
    std::unique_lock lock(mutex_);

    if (free_list_.empty())
    {
        if (!expand())
        {
            return nullptr;
        }
    }

    if (free_list_.empty())
    {
        return nullptr;
    }

    void* block = free_list_.back();
    free_list_.pop_back();

    return block;
}

bool MemoryBucket::deallocate(void* block) noexcept
{
    if (block == nullptr)
    {
        return false;
    }

    std::unique_lock lock(mutex_);

    // 检查是否达到最大块数限制
    if (free_list_.size() >= max_blocks_)
    {
        // 释放到系统
#ifdef _WIN32
        ::free(block);
#else
        ::free(block);
#endif
        return true;
    }

    // 添加到空闲列表
    free_list_.push_back(block);
    return true;
}

std::size_t MemoryBucket::available_blocks() const noexcept
{
    std::shared_lock lock(mutex_);
    return free_list_.size();
}

bool MemoryBucket::expand() noexcept
{
    // 检查是否达到最大块数限制
    if (total_blocks_ >= max_blocks_)
    {
        return false;
    }

    // 一次扩展多个块以减少锁竞争
    const std::size_t expand_count = (std::min)(max_blocks_ - total_blocks_, std::size_t{16});

    std::size_t allocated = 0;
    for (std::size_t i = 0; i < expand_count; ++i)
    {
        void* block = nullptr;
#ifdef _WIN32
        block = ::_aligned_malloc(block_size_, alignment_);
#else
        block = ::aligned_alloc(alignment_, block_size_);
#endif

        if (block == nullptr)
        {
            break;
        }

        std::memset(block, 0, block_size_);
        free_list_.push_back(block);
        ++total_blocks_;
        ++allocated;
    }
    
    return allocated > 0;
}

// ParallelAllocator 实现

ParallelAllocator::ParallelAllocator(const MemoryPoolConfig& config)
    : config_(config)
{
    // 验证配置参数
    if (config_.alignment % 8 != 0)
    {
        config_.alignment = ((config_.alignment + 7) / 8) * 8;
    }

    if (config_.initial_size > config_.max_size)
    {
        config_.initial_size = config_.max_size;
    }

    // 初始化桶大小：8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, ...
    std::size_t block_size = 8;
    while (block_size <= 64 * 1024) // 最大64KB使用桶管理
    {
        buckets_.emplace_back(block_size, config_.alignment);
        block_size *= 2;
    }
}

ParallelAllocator::~ParallelAllocator() noexcept
{
    // 释放所有大内存块
    std::unique_lock lock(large_blocks_mutex_);
    for (void* block : large_blocks_)
    {
        if (block != nullptr)
        {
            // 获取描述符
            auto* desc = reinterpret_cast<BlockDescriptor*>(
                reinterpret_cast<std::uintptr_t>(block) - sizeof(BlockDescriptor));

            if (validate_block(block))
            {
#ifdef _WIN32
                ::_aligned_free(desc);
#else
                ::free(desc);
#endif
            }
        }
    }
    large_blocks_.clear();
}

void* ParallelAllocator::myalloc(std::size_t size, std::uint64_t processor_id) noexcept
{
    if (size == 0)
    {
        return nullptr;
    }

    // 检查大小是否溢出
    const std::size_t actual_size = calculate_actual_size(size);
    if (actual_size < size) // 溢出检查
    {
        return nullptr;
    }

    void* block = nullptr;

    if (actual_size <= 64 * 1024) // 小内存使用桶分配
    {
        const std::size_t bucket_idx = select_bucket(actual_size);
        if (bucket_idx >= buckets_.size())
        {
            return nullptr;
        }

        block = buckets_[bucket_idx].allocate();
        if (block == nullptr)
        {
            return nullptr;
        }

        // 初始化描述符
        init_block_descriptor(block, size, actual_size, processor_id);

        // 更新统计
        total_allocated_ += actual_size;
        total_used_ += size;
        allocation_count_++;
    }
    else // 大内存直接分配
    {
        block = allocate_large_block(size);
        if (block == nullptr)
        {
            return nullptr;
        }

        // 初始化描述符
        init_block_descriptor(block, size, actual_size, processor_id);

        // 添加到大内存块列表
        std::unique_lock lock(large_blocks_mutex_);
        large_blocks_.push_back(
            reinterpret_cast<void*>(
                reinterpret_cast<std::uintptr_t>(block) - sizeof(BlockDescriptor)));

        // 更新统计
        total_allocated_ += actual_size;
        total_used_ += size;
        allocation_count_++;
    }

    // 返回用户可用内存（跳过描述符）
    return reinterpret_cast<void*>(
        reinterpret_cast<std::uintptr_t>(block) + sizeof(BlockDescriptor));
}

bool ParallelAllocator::myfree(void* ptr) noexcept
{
    if (ptr == nullptr)
    {
        return false;
    }

    // 获取描述符指针
    void* block_start = reinterpret_cast<void*>(
        reinterpret_cast<std::uintptr_t>(ptr) - sizeof(BlockDescriptor));

    // 验证内存块完整性
    if (!validate_block(ptr))
    {
        return false;
    }

    auto* desc = reinterpret_cast<BlockDescriptor*>(block_start);

    // 原子减少引用计数
    const std::uint32_t old_ref = desc->ref_count.fetch_sub(1, std::memory_order_acq_rel);
    if (old_ref == 1) // 最后一个引用
    {
        // 根据大小决定释放策略
        if (desc->actual_size <= 64 * 1024)
        {
            const std::size_t bucket_idx = select_bucket(desc->actual_size);
            if (bucket_idx < buckets_.size())
            {
                if (!buckets_[bucket_idx].deallocate(block_start))
                {
                    // 桶拒绝接收，直接释放到系统
#ifdef _WIN32
                    ::_aligned_free(block_start);
#else
                    ::free(block_start);
#endif
                }
            }
            else
            {
#ifdef _WIN32
                ::_aligned_free(block_start);
#else
                ::free(block_start);
#endif
            }
        }
        else
        {
            // 从大内存块列表中移除
            std::unique_lock lock(large_blocks_mutex_);
            auto it = std::find(large_blocks_.begin(), large_blocks_.end(), block_start);
            if (it != large_blocks_.end())
            {
                large_blocks_.erase(it);
#ifdef _WIN32
                ::_aligned_free(block_start);
#else
                ::free(block_start);
#endif
            }
            else
            {
                // 未找到，直接释放
#ifdef _WIN32
                ::_aligned_free(block_start);
#else
                ::free(block_start);
#endif
            }
        }

        // 更新统计
        total_allocated_ -= desc->actual_size;
        total_used_ -= desc->size;
        free_count_++;
    }
    else if (old_ref == 0) // 双重释放检测
    {
        // 已经释放过了
        return false;
    }

    return true;
}

void ParallelAllocator::get_stats(std::size_t& total_allocated,
                                  std::size_t& total_used,
                                  std::size_t& fragmentation) const noexcept
{
    total_allocated = total_allocated_.load(std::memory_order_relaxed);
    total_used = total_used_.load(std::memory_order_relaxed);

    if (total_allocated > 0)
    {
        fragmentation = 100 - (total_used * 100 / total_allocated);
    }
    else
    {
        fragmentation = 0;
    }
}

bool ParallelAllocator::is_healthy() const noexcept
{
    // 检查统计信息是否合理
    const std::size_t allocated = total_allocated_.load(std::memory_order_relaxed);
    const std::size_t used = total_used_.load(std::memory_order_relaxed);

    if (allocated < used)
    {
        return false;
    }

    // 检查是否内存泄漏（简化检查）
    if (allocation_count_.load(std::memory_order_relaxed) <
        free_count_.load(std::memory_order_relaxed))
    {
        return false;
    }

    return true;
}

bool ParallelAllocator::validate_block(void* ptr) noexcept
{
    if (ptr == nullptr)
    {
        return false;
    }

    // 获取描述符
    auto* desc = reinterpret_cast<BlockDescriptor*>(
        reinterpret_cast<std::uintptr_t>(ptr) - sizeof(BlockDescriptor));

    // 检查魔法数字
    if (desc->magic != BlockDescriptor::MAGIC_NUMBER)
    {
        return false;
    }

    // 检查大小合理性
    if (desc->size == 0 || desc->actual_size == 0)
    {
        return false;
    }

    if (desc->actual_size < desc->size)
    {
        return false;
    }

    // 检查对齐
    if (reinterpret_cast<std::uintptr_t>(ptr) % 8 != 0)
    {
        return false;
    }

    return true;
}

std::size_t ParallelAllocator::select_bucket(std::size_t size) const noexcept
{
    if (size <= 8) return 0;

    // 计算2的幂的索引
    std::size_t power = 0;
    std::size_t temp = size - 1;
    while (temp >>= 1)
    {
        ++power;
    }

    std::size_t bucket_size = 1ULL << (power + 1);
    if (bucket_size < size)
    {
        bucket_size <<= 1;
    }

    // 确保最小8字节
    bucket_size = std::max(bucket_size, std::size_t{8});

    // 计算桶索引
    std::size_t idx = 0;
    std::size_t current_size = 8;
    while (current_size < bucket_size && idx < buckets_.size())
    {
        current_size <<= 1;
        ++idx;
    }

    return std::min(idx, buckets_.size() - 1);
}

std::size_t ParallelAllocator::calculate_actual_size(std::size_t size) const noexcept
{
    // 计算包含描述符的总大小
    std::size_t total_size = size + sizeof(BlockDescriptor);

    // 向上对齐到配置的对齐要求
    if (total_size % config_.alignment != 0)
    {
        total_size = ((total_size + config_.alignment - 1) / config_.alignment) * config_.alignment;
    }

    // 确保至少8字节对齐
    if (total_size % 8 != 0)
    {
        total_size = ((total_size + 7) / 8) * 8;
    }

    return total_size;
}

void* ParallelAllocator::allocate_large_block(std::size_t size) noexcept
{
    const std::size_t actual_size = calculate_actual_size(size);

    // 使用平台特定的对齐分配
    void* block = nullptr;
#ifdef _WIN32
    block = ::_aligned_malloc(actual_size, config_.alignment);
#else
    block = ::aligned_alloc(config_.alignment, actual_size);
#endif

    if (block == nullptr)
    {
        return nullptr;
    }

    // 初始化内存为0
    std::memset(block, 0, actual_size);

    return block;
}

bool ParallelAllocator::deallocate_large_block(void* block) noexcept
{
    if (block == nullptr)
    {
        return false;
    }

#ifdef _WIN32
    ::_aligned_free(block);
#else
    ::free(block);
#endif
    return true;
}

void ParallelAllocator::init_block_descriptor(void* block,
                                              std::size_t size,
                                              std::size_t actual_size,
                                              std::uint64_t processor_id) noexcept
{
    auto* desc = reinterpret_cast<BlockDescriptor*>(block);

    desc->size = size;
    desc->actual_size = actual_size;
    desc->ref_count.store(1, std::memory_order_relaxed);
    desc->magic = BlockDescriptor::MAGIC_NUMBER;
    desc->processor_id = processor_id;
}

// GlobalAllocator 实现

std::unique_ptr<ParallelAllocator> GlobalAllocator::allocator_ = nullptr;
std::once_flag GlobalAllocator::init_flag_;

ParallelAllocator& GlobalAllocator::instance()
{
    std::call_once(init_flag_, []() {
        if (allocator_ == nullptr)
        {
            allocator_ = std::make_unique<ParallelAllocator>();
        }
    });

    return *allocator_;
}

void GlobalAllocator::initialize(const MemoryPoolConfig& config)
{
    std::call_once(init_flag_, [&config]() {
        allocator_ = std::make_unique<ParallelAllocator>(config);
    });
}

void GlobalAllocator::destroy() noexcept
{
    allocator_.reset();
}

// C接口实现

void* parallel_malloc(std::size_t size)
{
    return GlobalAllocator::instance().myalloc(size, 0);
}

void parallel_free(void* ptr)
{
    GlobalAllocator::instance().myfree(ptr);
}

} // namespace parallel_allocator
