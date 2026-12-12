#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cay.h"

int run_makepkg(const char *dir, int noconfirm)
{
    pid_t pid = fork();
    if (pid < 0) {
        perror("cay: fork");
        return 1;
    }
    if (pid == 0) {
        if (chdir(dir)) {
            perror("cay: chdir");
            _exit(1);
        }
        char *argv[4];
        int n = 0;
        argv[n++] = "makepkg";
        argv[n++] = "-si";
        if (noconfirm)
            argv[n++] = "--noconfirm";
        argv[n] = NULL;

        execvp("makepkg", argv);
        perror("cay: makepkg");
        _exit(127);
    }

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
        ;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}
