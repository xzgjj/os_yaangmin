# Makefile for BST test with enhanced debugging and memory checking

# Compiler and flags
CC = gcc
CFLAGS_BASE = -I../headers -Wall -Wextra

# Debug builds
CFLAGS_DEBUG = $(CFLAGS_BASE) -g3 -O0 -fno-omit-frame-pointer
CFLAGS_DEBUG_FULL = $(CFLAGS_DEBUG) -DDEBUG -D_DEBUG

# Memory checking tools
CFLAGS_ASAN = $(CFLAGS_DEBUG) -fsanitize=address -fno-omit-frame-pointer
CFLAGS_UBSAN = $(CFLAGS_DEBUG) -fsanitize=undefined
CFLAGS_TSAN = $(CFLAGS_DEBUG) -fsanitize=thread
CFLAGS_MSAN = $(CFLAGS_DEBUG) -fsanitize=memory
CFLAGS_ALL_SANITIZERS = $(CFLAGS_DEBUG) -fsanitize=address,undefined,leak

# Source files
SRCS = ../malloc/bst.c test_bst.c ../common/convert.c
TARGET = bst_test

# Default target
all: debug

# Standard debug build (recommended for GDB)
debug: CFLAGS = $(CFLAGS_DEBUG_FULL)
debug: $(TARGET)

# Debug with full symbols
debug_full: CFLAGS = $(CFLAGS_DEBUG_FULL) -ggdb3 -fvar-tracking -fvar-tracking-assignments
debug_full: $(TARGET)

# AddressSanitizer (detects memory errors)
asan: CFLAGS = $(CFLAGS_ASAN)
asan: LDFLAGS = -fsanitize=address
asan: $(TARGET)

# UndefinedBehaviorSanitizer (detects undefined behavior)
ubsan: CFLAGS = $(CFLAGS_UBSAN)
ubsan: LDFLAGS = -fsanitize=undefined
ubsan: $(TARGET)

# ThreadSanitizer (detects data races)
tsan: CFLAGS = $(CFLAGS_TSAN)
tsan: LDFLAGS = -fsanitize=thread
tsan: $(TARGET)

# All sanitizers combined
all_san: CFLAGS = $(CFLAGS_ALL_SANITIZERS)
all_san: LDFLAGS = -fsanitize=address,undefined,leak
all_san: $(TARGET)

# Build the target
$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDFLAGS)

# Run tests
run: debug
	./$(TARGET)

run_asan: asan
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 ./$(TARGET)

run_ubsan: ubsan
	UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TARGET)

# GDB debugging
gdb: debug
	gdb ./$(TARGET)

gdb_asan: asan
	gdb ./$(TARGET)

# Valgrind memory check
valgrind: debug
	valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./$(TARGET)

# Clean up
clean:
	rm -f $(TARGET) *.o core vgcore.* *.log

# Help
help:
	@echo "Available targets:"
	@echo "  all/debug      - Standard debug build (default)"
	@echo "  debug_full     - Debug with maximum symbols"
	@echo "  asan           - Build with AddressSanitizer"
	@echo "  ubsan          - Build with UndefinedBehaviorSanitizer"
	@echo "  tsan           - Build with ThreadSanitizer"
	@echo "  all_san        - Build with all sanitizers"
	@echo "  run            - Run standard debug build"
	@echo "  run_asan       - Run with AddressSanitizer"
	@echo "  run_ubsan      - Run with UndefinedBehaviorSanitizer"
	@echo "  gdb            - Debug with GDB"
	@echo "  gdb_asan       - Debug with ASAN build"
	@echo "  valgrind       - Run with Valgrind"
	@echo "  clean          - Clean build files"
	@echo "  help           - Show this help"

.PHONY: all debug debug_full asan ubsan tsan all_san run run_asan run_ubsan gdb gdb_asan valgrind clean help
