// Copyright 2024 Parallel Allocator
// Author: DeepSeek AI Assistant

#include "parallel_allocator.hpp"
#include <iostream>
#include <thread>
#include <vector>
#include <atomic>
#include <chrono>
#include <cassert>

using namespace parallel_allocator;

void test_basic_allocation()
{
    std::cout << "Testing basic allocation...\n";
    
    ParallelAllocator allocator;
    
    // 测试不同大小的分配
    for (std::size_t size : {8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096})
    {
        void* ptr = allocator.myalloc(size, 0);
        assert(ptr != nullptr);
        assert(reinterpret_cast<std::uintptr_t>(ptr) % 8 == 0);
        
        // 写入数据
        std::memset(ptr, 0xAA, size);
        
        // 释放
        assert(allocator.myfree(ptr));
    }
    
    std::cout << "Basic allocation test passed\n";
}

void test_alignment()
{
    std::cout << "Testing alignment...\n";
    
    ParallelAllocator allocator;
    
    for (std::size_t size = 1; size <= 1024; ++size)
    {
        void* ptr = allocator.myalloc(size, 0);
        assert(ptr != nullptr);
        
        std::uintptr_t addr = reinterpret_cast<std::uintptr_t>(ptr);
        assert((addr & 0x7) == 0); // 低3位必须为0
        
        allocator.myfree(ptr);
    }
    
    std::cout << "Alignment test passed\n";
}

void test_concurrent_allocation()
{
    std::cout << "Testing concurrent allocation...\n";
    
    ParallelAllocator allocator;
    constexpr int num_threads = 8;
    constexpr int allocations_per_thread = 1000;
    std::vector<std::thread> threads;
    std::atomic<int> success_count{0};
    
    for (int t = 0; t < num_threads; ++t)
    {
        threads.emplace_back([&, t]() {
            std::vector<void*> allocations;
            allocations.reserve(allocations_per_thread);
            
            for (int i = 0; i < allocations_per_thread; ++i)
            {
                std::size_t size = (i % 64 + 1) * 8; // 8-512字节
                void* ptr = allocator.myalloc(size, t);
                if (ptr != nullptr)
                {
                    allocations.push_back(ptr);
                    success_count++;
                    
                    // 写入线程ID
                    std::memset(ptr, t, size);
                }
            }
            
            // 释放所有分配的内存
            for (void* ptr : allocations)
            {
                assert(allocator.myfree(ptr));
            }
        });
    }
    
    for (auto& thread : threads)
    {
        thread.join();
    }
    
    std::cout << "Concurrent allocation test passed: "
              << success_count.load() << " successful allocations\n";
}

void test_cross_processor_free()
{
    std::cout << "Testing cross-processor free...\n";
    
    ParallelAllocator allocator;
    constexpr int num_threads = 4;
    std::vector<std::thread> threads;
    std::atomic<int> free_success{0};
    
    // 线程0分配内存
    void* cross_ptr = allocator.myalloc(256, 0);
    assert(cross_ptr != nullptr);
    
    // 其他线程尝试释放
    for (int t = 1; t < num_threads; ++t)
    {
        threads.emplace_back([&, t]() {
            // 尝试释放其他线程分配的内存
            bool result = allocator.myfree(cross_ptr);
            if (result)
            {
                free_success.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }
    
    for (auto& thread : threads)
    {
        thread.join();
    }

    assert(free_success.load(std::memory_order_relaxed) == 1);
    
    std::cout << "Cross-processor free test passed\n";
}

void test_fragmentation()
{
    std::cout << "Testing fragmentation handling...\n";
    
    MemoryPoolConfig config;
    config.initial_size = 1024 * 1024; // 1MB
    ParallelAllocator allocator(config);
    
    std::vector<void*> small_allocations;
    std::vector<void*> large_allocations;
    
    // 分配许多小块
    for (int i = 0; i < 1000; ++i)
    {
        void* ptr = allocator.myalloc(16, 0);
        if (ptr)
        {
            small_allocations.push_back(ptr);
        }
    }
    
    // 释放所有小块（间隔释放制造碎片）
    for (std::size_t i = 0; i < small_allocations.size(); i += 2)
    {
        allocator.myfree(small_allocations[i]);
    }
    for (std::size_t i = 1; i < small_allocations.size(); i += 2)
    {
        allocator.myfree(small_allocations[i]);
    }
    
    // 尝试分配大块（可能失败，这是允许的）
    void* large_ptr = allocator.myalloc(64 * 1024, 0);
    if (large_ptr)
    {
        allocator.myfree(large_ptr);
    }
    
    std::cout << "Fragmentation test completed\n";
}

void test_error_handling()
{
    std::cout << "Testing error handling...\n";
    
    // 测试无效参数
    ParallelAllocator allocator;
    
    // 分配0字节应该返回nullptr
    void* ptr = allocator.myalloc(0, 0);
    assert(ptr == nullptr);
    
    // 释放nullptr应该返回false
    assert(!allocator.myfree(nullptr));
    
    // 双重释放检测
    void* valid_ptr = allocator.myalloc(64, 0);
    assert(valid_ptr != nullptr);
    assert(allocator.myfree(valid_ptr));
    assert(!allocator.myfree(valid_ptr)); // 第二次应该失败
    
    std::cout << "Error handling test passed\n";
}

void test_performance()
{
    std::cout << "Testing performance...\n";
    
    ParallelAllocator allocator;
    constexpr int iterations = 100000;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int i = 0; i < iterations; ++i)
    {
        void* ptr = allocator.myalloc(64, 0);
        if (ptr)
        {
            allocator.myfree(ptr);
        }
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    
    std::cout << "Performance test: " << iterations
              << " allocations/deallocations in "
              << duration.count() << " ms\n";
}

int main()
{
    std::cout << "Starting Parallel Allocator Tests\n";
    std::cout << "==============================\n\n";

    test_basic_allocation();
    test_alignment();
    test_error_handling();
    test_concurrent_allocation();
    test_cross_processor_free();
    test_fragmentation();
    test_performance();

    std::cout << "\n==============================\n";
    std::cout << "All tests passed successfully!\n";

    return 0;
}
