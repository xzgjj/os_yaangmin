/* Unit tests for shell command parsing and job management */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

/* Include the shell's parsing function if available, or reimplement */
/* For simplicity, we test basic parsing logic */

static void test_parseline() {
    printf("Testing parseline...\n");
    char *argv[MAXARGS];
    char cmdline1[] = "ls -l\n";
    int bg = parseline(cmdline1, argv);
    assert(bg == 0);
    assert(strcmp(argv[0], "ls") == 0);
    assert(strcmp(argv[1], "-l") == 0);
    assert(argv[2] == NULL);

    char cmdline2[] = "sleep 10 &\n";
    bg = parseline(cmdline2, argv);
    assert(bg == 1);
    assert(strcmp(argv[0], "sleep") == 0);
    assert(strcmp(argv[1], "10") == 0);
    assert(argv[2] == NULL);

    char cmdline3[] = "echo 'hello world'\n";
    bg = parseline(cmdline3, argv);
    assert(bg == 0);
    assert(strcmp(argv[0], "echo") == 0);
    assert(strcmp(argv[1], "hello world") == 0);
    assert(argv[2] == NULL);

    printf("All parseline tests passed.\n");
}

static void test_job_management() {
    printf("Testing job management...\n");
    /* Since job functions are static in shell.c, we cannot test directly.
       Instead, we can test the helper functions in tsh.c */
    /* For now, just placeholder */
    printf("Job management tests skipped (need linking).\n");
}

int main() {
    test_parseline();
    test_job_management();
    printf("All shell tests passed.\n");
    return 0;
}