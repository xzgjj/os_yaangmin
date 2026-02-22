cmake_minimum_required(VERSION 3.15)
project(ParallelAllocator CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 根据平台设置编译器选项
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(CMAKE_CXX_FLAGS "-Wall -Wextra -Wpedantic -Wno-missing-field-initializers -fexceptions -fno-rtti")
    
    # 只有在调试模式下才启用sanitizer
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=address,undefined -fno-omit-frame-pointer")
    endif()
    
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -O0 -g")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")
elseif(MSVC)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W4")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /EHsc")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /Od /Zi")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2")
endif()

# 设置构建目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# 包含目录
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# 项目结构
set(SOURCES
    src/parallel_allocator.cpp
)

set(HEADERS
    include/parallel_allocator.hpp
)

# 构建静态库
add_library(parallel_allocator STATIC ${SOURCES} ${HEADERS})
target_include_directories(parallel_allocator PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# 检查test_allocator.cpp文件是否存在
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/test_allocator.cpp")
    # 测试可执行文件
    add_executable(test_allocator src/test_allocator.cpp)
    target_link_libraries(test_allocator parallel_allocator)
    message(STATUS "Found test_allocator.cpp in src/ directory")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test/test_allocator.cpp")
    # 如果在test目录下
    add_executable(test_allocator test/test_allocator.cpp)
    target_link_libraries(test_allocator parallel_allocator)
    message(STATUS "Found test_allocator.cpp in test/ directory")
else()
    message(WARNING "test_allocator.cpp not found in src/ or test/ directory")
endif()

# 检查demo.cpp文件是否存在
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/demo.cpp")
    # 演示可执行文件
    add_executable(demo src/demo.cpp)
    target_link_libraries(demo parallel_allocator)
    message(STATUS "Found demo.cpp in src/ directory")
else()
    message(STATUS "demo.cpp not found, skipping demo target")
endif()

# 安装目标（可选）
if(NOT CMAKE_SKIP_INSTALL_RULES)
    install(TARGETS parallel_allocator
        ARCHIVE DESTINATION lib
        LIBRARY DESTINATION lib
        RUNTIME DESTINATION bin
    )
    
    install(FILES ${HEADERS} DESTINATION include/parallel_allocator)
endif()
