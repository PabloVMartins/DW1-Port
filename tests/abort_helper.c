/* Test helper: runs a function in a child process and says whether it ended with abort().
 * Kept separate because Sony's headers conflict with sys/wait.h and unistd.h. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

int expect_abort(void (*fn)(void))
{
    pid_t pid = fork();
    int st = 0;
    if (pid == 0) {
        fclose(stderr);
        fn();
        _exit(0);
    }
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

/* Memory at a high address (0x30000000), out of the 24-bit range. */
void *alloc_high(unsigned n)
{
    void *p = mmap((void *)0x30000000, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? 0 : p;
}
