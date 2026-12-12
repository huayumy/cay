#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <git2.h>

#include "cay.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

int cay_clone(const char *pkg, const char *dest)
{
    if (!valid_pkgname(pkg)) {
        fprintf(stderr, "cay: invalid package name: %s\n", pkg);
        return 1;
    }

    char url[PATH_MAX];
    if (snprintf(url, sizeof url, "%s/%s.git", aur_base(), pkg) >=
        (int)sizeof url) {
        fprintf(stderr, "cay: package name too long\n");
        return 1;
    }

    if (git_libgit2_init() < 0) {
        fprintf(stderr, "cay: failed to initialize libgit2\n");
        return 1;
    }

    git_repository *repo = NULL;
    int err = git_clone(&repo, url, dest, NULL);

    char msg[512] = "unknown error";
    if (err) {
        const git_error *ge = git_error_last();
        if (ge && ge->message)
            snprintf(msg, sizeof msg, "%s", ge->message);
    }
    if (repo)
        git_repository_free(repo);
    git_libgit2_shutdown();

    if (err) {
        fprintf(stderr, "cay: failed to clone %s: %s\n", pkg, msg);
        rmrf(dest);
        return 1;
    }

    char pkgbuild[PATH_MAX];
    if (snprintf(pkgbuild, sizeof pkgbuild, "%s/PKGBUILD", dest) >=
        (int)sizeof pkgbuild) {
        fprintf(stderr, "cay: path too long\n");
        rmrf(dest);
        return 1;
    }
    if (!file_exists(pkgbuild)) {
        fprintf(stderr, "cay: %s: no PKGBUILD in AUR repository\n", pkg);
        rmrf(dest);
        return 1;
    }
    return 0;
}
