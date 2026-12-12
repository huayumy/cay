#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <ftw.h>

#include "cay.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

int cay_color;
int cay_noconfirm;
int cay_noreview;
int cay_dryrun;

const char *cay_cache_dir(void)
{
    static char buf[PATH_MAX];
    const char *c = getenv("CAY_CACHE");
    if (c && *c) {
        snprintf(buf, sizeof buf, "%s", c);
        return buf;
    }
    const char *x = getenv("XDG_CACHE_HOME");
    if (x && *x) {
        snprintf(buf, sizeof buf, "%s/cay", x);
    } else {
        const char *h = getenv("HOME");
        snprintf(buf, sizeof buf, "%s/.cache/cay", (h && *h) ? h : ".");
    }
    return buf;
}

int mkdir_p(const char *path)
{
    char tmp[PATH_MAX];
    size_t n = strlen(path);
    if (!n || n >= sizeof tmp) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(tmp, path, n + 1);
    while (n > 1 && tmp[n - 1] == '/')
        tmp[--n] = '\0';

    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        if (mkdir(tmp, 0755) && errno != EEXIST)
            return -1;
        *p = '/';
    }
    if (mkdir(tmp, 0755) && errno != EEXIST)
        return -1;
    return 0;
}

static int rm_cb(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
    (void)st;
    (void)type;
    (void)ftw;
    return remove(path);
}

void rmrf(const char *path)
{
    if (!path || !*path)
        return;
    if (nftw(path, rm_cb, 32, FTW_DEPTH | FTW_PHYS))
        remove(path);
}

int valid_pkgname(const char *name)
{
    if (!name || !*name || *name == '-')
        return 0;
    size_t len = strlen(name);
    if (len > 200)
        return 0;
    for (const char *p = name; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '@' || c == '.' || c == '_' ||
              c == '+' || c == '-'))
            return 0;
    }
    return 1;
}

int path_is_dir(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int path_exists(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0;
}

int file_exists(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int confirm(const char *fmt, ...)
{
    if (cay_noconfirm)
        return 1;
    if (!isatty(STDIN_FILENO)) {
        fprintf(stderr, "cay: no terminal available for confirmation (use --noconfirm)\n");
        return 0;
    }

    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf(" [y/N] ");
    fflush(stdout);

    char line[64];
    if (!fgets(line, sizeof line, stdin))
        return 0;
    return line[0] == 'y' || line[0] == 'Y';
}

int spawn(char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0)
        return 127;
    if (pid == 0) {
        execvp(argv[0], argv);
        _exit(127);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
        ;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

char *run_capture(char *const argv[], int *status)
{
    int fd[2];
    if (pipe(fd))
        return NULL;

    pid_t pid = fork();
    if (pid < 0) {
        close(fd[0]);
        close(fd[1]);
        return NULL;
    }
    if (pid == 0) {
        dup2(fd[1], STDOUT_FILENO);
        close(fd[0]);
        close(fd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fd[1]);

    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (!buf) {
        close(fd[0]);
        waitpid(pid, NULL, 0);
        return NULL;
    }

    for (;;) {
        if (len + 1 >= cap) {
            size_t ncap = cap * 2;
            char *nb = realloc(buf, ncap);
            if (!nb) {
                free(buf);
                close(fd[0]);
                waitpid(pid, NULL, 0);
                return NULL;
            }
            buf = nb;
            cap = ncap;
        }
        ssize_t r = read(fd[0], buf + len, cap - len - 1);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (r == 0)
            break;
        len += (size_t)r;
    }
    close(fd[0]);

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
        ;
    if (status)
        *status = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    buf[len] = '\0';
    return buf;
}

void print_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        fwrite(buf, 1, n, stdout);
    fclose(f);
}
