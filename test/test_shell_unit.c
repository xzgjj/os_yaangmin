/* Unit tests for shell functions */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

/* Copy necessary constants and function from tsh.c */
#define MAXLINE    1024
#define MAXARGS     128

/* parseline - Parse the command line and build the argv array.
 *
 * Characters enclosed in single quotes are treated as a single
 * argument.  Return true if the user has requested a BG job, false if
 * the user has requested a FG job.
 */
int parseline(const char *cmdline, char **argv)
{
    static char array[MAXLINE]; /* holds local copy of command line */
    char *buf = array;          /* ptr that traverses command line */
    char *delim;                /* points to first space delimiter */
    int argc;                   /* number of args */
    int bg;                     /* background job? */

    strcpy(buf, cmdline);
    buf[strlen(buf)-1] = ' ';  /* replace trailing '\n' with space */
    while (*buf && (*buf == ' ')) /* ignore leading spaces */
	buf++;

    /* Build the argv list */
    argc = 0;
    if (*buf == '\'') {
	buf++;
	delim = strchr(buf, '\'');
    }
    else {
	delim = strchr(buf, ' ');
    }

    while (delim) {
	argv[argc++] = buf;
	*delim = '\0';
	buf = delim + 1;
	while (*buf && (*buf == ' ')) /* ignore spaces */
	       buf++;

	if (*buf == '\'') {
	    buf++;
	    delim = strchr(buf, '\'');
	}
	else {
	    delim = strchr(buf, ' ');
	}
    }
    argv[argc] = NULL;

    if (argc == 0)  /* ignore blank line */
	return 1;

    /* should the job run in the background? */
    if ((bg = (*argv[argc-1] == '&')) != 0) {
	argv[--argc] = NULL;
    }
    return bg;
}

/* Test parseline function */
static void test_parseline() {
    printf("Testing parseline...\n");
    char *argv[MAXARGS];

    /* Test 1: simple command */
    char cmd1[] = "ls -l\n";
    int bg = parseline(cmd1, argv);
    assert(bg == 0);
    assert(strcmp(argv[0], "ls") == 0);
    assert(strcmp(argv[1], "-l") == 0);
    assert(argv[2] == NULL);

    /* Test 2: background job */
    char cmd2[] = "sleep 10 &\n";
    bg = parseline(cmd2, argv);
    assert(bg == 1);
    assert(strcmp(argv[0], "sleep") == 0);
    assert(strcmp(argv[1], "10") == 0);
    assert(argv[2] == NULL);

    /* Test 3: quoted arguments */
    char cmd3[] = "echo 'hello world'\n";
    bg = parseline(cmd3, argv);
    assert(bg == 0);
    assert(strcmp(argv[0], "echo") == 0);
    assert(strcmp(argv[1], "hello world") == 0);
    assert(argv[2] == NULL);

    /* Test 4: empty line */
    char cmd4[] = "\n";
    bg = parseline(cmd4, argv);
    assert(bg == 1); /* blank line returns 1 */

    /* Test 5: multiple spaces */
    char cmd5[] = "   ls   -l   \n";
    bg = parseline(cmd5, argv);
    assert(bg == 0);
    assert(strcmp(argv[0], "ls") == 0);
    assert(strcmp(argv[1], "-l") == 0);
    assert(argv[2] == NULL);

    printf("All parseline tests passed.\n");
}

/* Test job helper functions - need to link with tsh.o */
/* For now, just placeholder */

int main() {
    test_parseline();
    printf("\nAll shell unit tests passed.\n");
    return 0;
}