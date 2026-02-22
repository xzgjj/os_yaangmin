//

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>

// ==========================================
// 前向声明（解决隐式声明问题）
// ==========================================

// 核心分配器函数
int mm_init(void);
void *mm_malloc(uint32_t size);
void mm_free(void *ptr);
void mm_print_free_list(void);
void mm_check_heap(void);

// 测试辅助函数（必须在使用前声明）
uint8_t *test_get_heap_base(void);
void test_reset(void);

// 内部辅助函数
static inline uint64_t get_epilogue(void);
static inline uint64_t get_firstblock(void);

// ==========================================
// 核心分配器代码
// ==========================================

typedef struct free_node {
    struct free_node *prev;
    struct free_node *next;
} free_node_t;

// 全局变量
uint64_t heap_start_vaddr;
uint64_t heap_end_vaddr;
free_node_t *free_list_head = NULL;

// 辅助函数
static inline free_node_t *get_node_ptr(uint64_t header) {
    return (free_node_t *)(header + 4);
}

static inline uint64_t get_header_from_node(free_node_t *node) {
    return (uint64_t)node - 4;
}

static inline int is_in_heap(uint64_t vaddr) {
    return (heap_start_vaddr <= vaddr && vaddr < heap_end_vaddr);
}

static inline uint64_t get_payload_addr(uint64_t vaddr) {
    return (vaddr + 7) & ~0x7;
}

static inline uint64_t get_header_addr(uint64_t vaddr) {
    return get_payload_addr(vaddr) - 4;
}

static inline uint64_t get_footer_addr(uint64_t vaddr) {
    uint64_t header = get_header_addr(vaddr);
    uint32_t size = *(uint32_t *)header & ~0x7;
    return header + size - 4;
}

static inline uint64_t get_nextheader(uint64_t vaddr) {
    uint64_t header = get_header_addr(vaddr);
    uint32_t size = *(uint32_t *)header & ~0x7;
    return header + size;
}

static inline uint64_t get_prevheader(uint64_t vaddr) {
    uint64_t header = get_header_addr(vaddr);
    if (header <= heap_start_vaddr + 12) {
        return 0;
    }
    uint32_t prev_footer = header - 4;
    uint32_t prev_size;
    memcpy(&prev_size, (void*)(uintptr_t)prev_footer, 4);
    prev_size &= ~0x7;
    return header - prev_size;
}

static inline uint32_t get_allocated(uint64_t header) {
    return (*(uint32_t *)header) & 0x1;
}

static inline uint32_t get_blocksize(uint64_t header) {
    return (*(uint32_t *)header) & ~0x7;
}

static inline void set_header(uint64_t header, uint32_t size, uint32_t alloc) {
    *(uint32_t *)header = size | alloc;
}

static inline void set_footer(uint64_t footer, uint32_t size, uint32_t alloc) {
    *(uint32_t *)footer = size | alloc;
}

static inline uint64_t get_prologue() {
    return heap_start_vaddr + 4;
}

static inline uint64_t get_epilogue() {
    return heap_end_vaddr - 4;
}

static inline uint64_t get_firstblock() {
    return heap_start_vaddr + 12;
}

// 链表操作
static void free_list_insert(uint64_t header) {
    free_node_t *node = get_node_ptr(header);

    if (free_list_head == NULL) {
        node->prev = node;
        node->next = node;
        free_list_head = node;
    } else {
        free_node_t *tail = free_list_head->prev;
        node->next = free_list_head;
        node->prev = tail;
        free_list_head->prev = node;
        tail->next = node;
        free_list_head = node;
    }
}

static void free_list_remove(uint64_t header) {
    free_node_t *node = get_node_ptr(header);

    if (node->next == node) {
        free_list_head = NULL;
    } else {
        node->prev->next = node->next;
        node->next->prev = node->prev;
        if (node == free_list_head) {
            free_list_head = node->next;
        }
    }

    node->prev = NULL;
    node->next = NULL;
}

static uint64_t free_list_search(uint32_t required_size) {
    if (free_list_head == NULL) {
        return 0;
    }

    free_node_t *current = free_list_head;
    free_node_t *start = current;

    do {
        uint64_t header = get_header_from_node(current);
        uint32_t blocksize = get_blocksize(header);
        uint32_t allocated = get_allocated(header);

        if (allocated == 0 && blocksize >= required_size) {
            return header;
        }

        current = current->next;
    } while (current != start);

    return 0;
}

// 核心函数实现
int mm_init(void) {
    heap_start_vaddr = (uint64_t)test_get_heap_base();
    heap_end_vaddr = heap_start_vaddr + 4096;

    // 序言块：8字节
    uint64_t prologue_header = heap_start_vaddr + 4;
    set_header(prologue_header, 8, 1);
    set_footer(prologue_header + 4, 8, 1);

    // 结尾块：4字节
    uint64_t epilogue = get_epilogue();
    set_header(epilogue, 0, 1);

    // 初始空闲块：4080字节
    uint64_t first_header = get_firstblock();
    uint32_t first_size = 4080;

    set_header(first_header, first_size, 0);
    set_footer(first_header + first_size - 4, first_size, 0);

    free_list_head = NULL;
    free_list_insert(first_header);

    return 1;
}

static void split_block(uint64_t header, uint32_t asize) {
    uint32_t csize = get_blocksize(header);

    if (csize - asize >= 24) {
        set_header(header, asize, 1);
        set_footer(header + asize - 4, asize, 1);

        uint64_t new_header = header + asize;
        uint32_t new_size = csize - asize;

        set_header(new_header, new_size, 0);
        set_footer(new_header + new_size - 4, new_size, 0);

        free_list_insert(new_header);
    } else {
        set_header(header, csize, 1);
        set_footer(header + csize - 4, csize, 1);
    }
}

static uint64_t coalesce(uint64_t header) {
    uint64_t prev_footer = header - 4;
    uint64_t next_header = get_nextheader(header);

    uint32_t prev_alloc = 1;
    uint32_t next_alloc = 1;

    if (header > heap_start_vaddr + 12) {
        prev_alloc = (*(uint32_t *)prev_footer) & 0x1;
    }

    if (next_header < heap_end_vaddr - 4) {
        next_alloc = get_allocated(next_header);
    }

    uint32_t size = get_blocksize(header);

    if (!prev_alloc) {
        uint32_t prev_size = get_blocksize(prev_footer);
        uint64_t prev_header = header - prev_size;
        free_list_remove(prev_header);
        header = prev_header;
        size += prev_size;
    }

    if (!next_alloc) {
        free_list_remove(next_header);
        size += get_blocksize(next_header);
    }

    set_header(header, size, 0);
    set_footer(header + size - 4, size, 0);

    return header;
}

static void *extend_heap(uint32_t asize) {
    uint32_t size = (asize + 4095) & ~4095;
    uint64_t old_end = heap_end_vaddr;

    heap_end_vaddr += size;

    uint64_t epilogue = get_epilogue();
    set_header(epilogue, 0, 1);

    uint64_t header = (old_end == heap_start_vaddr + 4096) ? old_end - 4 : old_end;
    set_header(header, size, 0);
    set_footer(header + size - 4, size, 0);

    header = coalesce(header);
    free_list_insert(header);

    return NULL;
}

void *mm_malloc(uint32_t size) {
    if (size == 0) return NULL;

    uint32_t asize = ((size + 7) & ~0x7) + 8;
    if (asize < 24) asize = 24;

    uint64_t found = free_list_search(asize);

    if (found != 0) {
        free_list_remove(found);
        split_block(found, asize);
        return (void *)get_payload_addr(found);
    }

    extend_heap(asize);

    found = free_list_search(asize);
    if (found != 0) {
        free_list_remove(found);
        split_block(found, asize);
        return (void *)get_payload_addr(found);
    }

    return NULL;
}

void mm_free(void *ptr) {
    if (!ptr) return;

    uint64_t header = get_header_addr((uint64_t)ptr);
    uint32_t size = get_blocksize(header);

    set_header(header, size, 0);
    set_footer(header + size - 4, size, 0);

    header = coalesce(header);
    free_list_insert(header);
}

void mm_print_free_list(void) {
    printf("Free list (head = %p):\n", (void *)free_list_head);

    if (free_list_head == NULL) {
        printf("  (empty)\n");
        return;
    }

    free_node_t *current = free_list_head;
    free_node_t *start = current;
    int count = 0;

    do {
        uint64_t header = get_header_from_node(current);
        uint32_t size = get_blocksize(header);
        printf("  [%d] header: 0x%08" PRIx64 ", size: %u, prev: %p, next: %p\n",
               count++, header, size,
               (void *)current->prev, (void *)current->next);
        current = current->next;
    } while (current != start);

    printf("Total free blocks: %d\n", count);
}

void mm_check_heap(void) {
    printf("Checking heap correctness...\n");

    if (free_list_head != NULL) {
        free_node_t *current = free_list_head;
        free_node_t *start = current;
        int visited = 0;

        do {
            uint64_t header = get_header_from_node(current);

            if (get_allocated(header) != 0) {
                printf("ERROR: Block at 0x%08" PRIx64 " is in free list but allocated!\n", header);
            }

            if (get_blocksize(header) < 24) {
                printf("ERROR: Block at 0x%08" PRIx64 " is too small (%u bytes) for free list!\n",
                       header, get_blocksize(header));
            }

            current = current->next;
            visited++;

            if (visited > 1000) {
                printf("ERROR: Possible circular list infinite loop!\n");
                break;
            }
        } while (current != start);
    }

    uint64_t current = get_firstblock();
    while (current < heap_end_vaddr - 4) {
        uint32_t size = get_blocksize(current);
        uint32_t alloc = get_allocated(current);

        if (size == 0) break;

        if (size >= 8) {
            uint64_t footer = current + size - 4;
            uint32_t footer_size = get_blocksize(footer);
            uint32_t footer_alloc = get_allocated(footer);

            if (size != footer_size || alloc != footer_alloc) {
                printf("ERROR: Header/footer mismatch at 0x%08" PRIx64 "\n", current);
            }
        }

        current += size;
    }

    printf("Heap check completed.\n");
}

// ==========================================
// 测试模块（放在最后）
// ==========================================

static uint8_t simulated_heap[4096 * 10];
static uint8_t *heap_base = simulated_heap;

uint8_t *test_get_heap_base(void) {
    return heap_base;
}

void test_reset(void) {
    memset(simulated_heap, 0, sizeof(simulated_heap));
}

void test_init(void) {
    printf("\n=== Test 1: Initialization ===\n");
    test_reset();
    mm_init();

    uint64_t prologue = heap_start_vaddr + 4;
    assert(get_blocksize(prologue) == 8);
    assert(get_allocated(prologue) == 1);

    uint64_t epilogue = heap_end_vaddr - 4;
    assert(get_blocksize(epilogue) == 0);
    assert(get_allocated(epilogue) == 1);

    uint64_t first = heap_start_vaddr + 12;
    assert(get_blocksize(first) == 4080);
    assert(get_allocated(first) == 0);

    printf("✓ Initialization test passed\n");
}

void test_basic_malloc_free(void) {
    printf("\n=== Test 2: Basic Malloc/Free ===\n");
    test_reset();
    mm_init();

    void *ptr1 = mm_malloc(16);
    assert(ptr1 != NULL);
    uint64_t h1 = (uint64_t)ptr1 - 4;
    assert(get_blocksize(h1) >= 24);
    assert(get_allocated(h1) == 1);

    void *ptr2 = mm_malloc(32);
    assert(ptr2 != NULL);
    uint64_t h2 = (uint64_t)ptr2 - 4;
    assert(get_blocksize(h2) >= 40);
    assert(get_allocated(h2) == 1);

    mm_free(ptr1);
    assert(get_allocated(h1) == 0);

    mm_free(ptr2);
    assert(get_allocated(h2) == 0);

    printf("✓ Basic malloc/free test passed\n");
}

void test_split(void) {
    printf("\n=== Test 3: Block Splitting ===\n");
    test_reset();
    mm_init();

    void *ptr = mm_malloc(16);
    assert(ptr != NULL);
    assert(free_list_head != NULL);

    uint64_t free_header = get_header_from_node(free_list_head);
    uint32_t free_size = get_blocksize(free_header);
    assert(free_size == 4080 - 24);

    printf("✓ Block splitting test passed\n");
}

void test_coalesce(void) {
    printf("\n=== Test 4: Coalescing ===\n");
    test_reset();
    mm_init();

    void *p1 = mm_malloc(16);
    void *p2 = mm_malloc(16);
    void *p3 = mm_malloc(16);

    mm_free(p2);
    uint64_t h2 = (uint64_t)p2 - 4;
    assert(get_allocated(h2) == 0);

    mm_free(p1);
    uint64_t h1 = (uint64_t)p1 - 4;
    uint32_t merged_size = get_blocksize(h1);
    assert(merged_size == get_blocksize(h2) + 24);

    mm_free(p3);
    uint64_t first = heap_start_vaddr + 12;
    assert(get_blocksize(first) == 4080);

    printf("✓ Coalescing test passed\n");
}

void test_extend(void) {
    printf("\n=== Test 5: Extend Heap ===\n");
    test_reset();
    mm_init();

    void *p1 = mm_malloc(4000);
    assert(p1 != NULL);

    void *p2 = mm_malloc(1000);
    assert(p2 != NULL);
    assert(heap_end_vaddr > heap_start_vaddr + 4096);

    mm_free(p1);
    mm_free(p2);

    assert(free_list_head != NULL);
    uint64_t free_header = get_header_from_node(free_list_head);
    uint32_t total_size = get_blocksize(free_header);
    assert(total_size >= 4080 + 4096);

    printf("✓ Extend heap test passed\n");
}

void test_edge_cases(void) {
    printf("\n=== Test 6: Edge Cases ===\n");
    test_reset();
    mm_init();

    void *p0 = mm_malloc(0);
    assert(p0 == NULL);

    void *p1 = mm_malloc(1);
    assert(p1 != NULL);
    uint64_t h1 = (uint64_t)p1 - 4;
    assert(get_blocksize(h1) == 24);

    void *p2 = mm_malloc(4000);
    assert(p2 != NULL);

    mm_free(p1);
    mm_free(p2);
    mm_check_heap();

    printf("✓ Edge cases test passed\n");
}

void test_stress(void) {
    printf("\n=== Test 7: Stress Pattern ===\n");
    test_reset();
    mm_init();

    void *ptrs[10];

    for (int i = 0; i < 10; i++) {
        ptrs[i] = mm_malloc(32);
        assert(ptrs[i] != NULL);
    }

    for (int i = 0; i < 10; i += 2) {
        mm_free(ptrs[i]);
    }

    for (int i = 0; i < 10; i += 2) {
        ptrs[i] = mm_malloc(32);
        assert(ptrs[i] != NULL);
    }

    for (int i = 0; i < 10; i++) {
        mm_free(ptrs[i]);
    }

    assert(free_list_head != NULL);
    assert(free_list_head->next == free_list_head);

    printf("✓ Stress test passed\n");
}

void test_free_list_integrity(void) {
    printf("\n=== Test 8: Free List Integrity ===\n");
    test_reset();
    mm_init();

    void *p1 = mm_malloc(24);
    void *p2 = mm_malloc(24);
    void *p3 = mm_malloc(24);

    mm_free(p1);
    mm_free(p2);
    mm_free(p3);

    assert(free_list_head != NULL);
    free_node_t *node = free_list_head;
    free_node_t *start = node;
    int count = 0;

    do {
        uint64_t header = get_header_from_node(node);
        assert(is_in_heap(header));
        assert(get_allocated(header) == 0);
        assert(get_blocksize(header) >= 24);
        assert(node->next->prev == node);
        assert(node->prev->next == node);

        node = node->next;
        count++;
    } while (node != start && count < 10);

    assert(count == 1);

    printf("✓ Free list integrity test passed\n");
}

int main() {
    printf("========================================\n");
    printf("  Memory Allocator Unit Tests\n");
    printf("========================================\n");

    test_init();
    test_basic_malloc_free();
    test_split();
    test_coalesce();
    test_extend();
    test_edge_cases();
    test_stress();
    test_free_list_integrity();

    printf("\n========================================\n");
    printf("  All tests passed! ✓\n");
    printf("========================================\n");

    return 0;
}
