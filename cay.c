#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <curl/curl.h>

#include "cay.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

typedef struct {
    char op;
    char mods[16];
    char **args;
    int nargs;
} cli;

static void usage(FILE *f)
{
    fprintf(f,
        "usage: cay <operation> [options] [packages...]\n"
        "\n"
        "operations:\n"
        "  -S <pkg>...    install from AUR (build in the package cache)\n"
        "  -Ss <kw>...    search the AUR\n"
        "  -Si <pkg>...   show AUR package information\n"
        "  -Syu           upgrade all installed AUR packages\n"
        "  -G <pkg>...    download PKGBUILD into the current directory\n"
        "  -R <pkg>...    uninstall packages\n"
        "  -Q             list installed foreign (AUR) packages\n"
        "  -Sc            clean the package cache\n"
        "\n"
        "options:\n"
        "  --noconfirm    do not ask for confirmation\n"
        "  --no-review    do not show PKGBUILD / diff before building\n"
        "  --dry-run      only show what would be done\n"
        "  -h, --help     show this help\n"
        "  -V, --version  show version\n"
        "\n"
        "environment:\n"
        "  CAY_CACHE      build directory (default: $XDG_CACHE_HOME/cay)\n"
        "  CAY_AUR_URL    AUR base URL (default: https://aur.archlinux.org)\n"
        "  NO_COLOR       disable colored output\n");
}

static const char *cache_dir_checked(void)
{
    const char *dir = cay_cache_dir();
    if (mkdir_p(dir)) {
        fprintf(stderr, "cay: cannot create cache directory %s: %s\n", dir,
                strerror(errno));
        return NULL;
    }
    return dir;
}

static int has_suffix(const char *s, const char *suffix)
{
    size_t ls = strlen(s), lf = strlen(suffix);
    return ls >= lf && !strcmp(s + ls - lf, suffix);
}

/* Compare one file. Returns 0 = unchanged, 1 = shown, -1 = error. */
static int diff_file(const char *olddir, const char *newdir, const char *name)
{
    char a[PATH_MAX], b[PATH_MAX];
    if (snprintf(a, sizeof a, "%s/%s", olddir, name) >= (int)sizeof a ||
        snprintf(b, sizeof b, "%s/%s", newdir, name) >= (int)sizeof b)
        return -1;

    if (!file_exists(b))
        return 0;
    if (!file_exists(a)) {
        printf("\n%s==>%s New file: %s%s%s\n", C_(C_YELLOW), C_(C_RESET),
               C_(C_BOLD), name, C_(C_RESET));
        print_file(b);
        printf("\n");
        return 1;
    }
    char *argv[] = {"diff", "-u", a, b, NULL};
    int st = spawn(argv);
    if (st == 0)
        return 0;
    if (st == 1)
        return 1;
    fprintf(stderr, "cay: diff exited with status %d\n", st);
    return -1;
}

/* Show PKGBUILD (new package) or the diff against the cached copy and ask.
 * Only PKGBUILD and *.install are compared; build artifacts are ignored. */
static int review_pkg(const char *pkg, const char *newdir, const char *olddir)
{
    char np[PATH_MAX];
    if (snprintf(np, sizeof np, "%s/PKGBUILD", newdir) >= (int)sizeof np) {
        fprintf(stderr, "cay: path too long\n");
        return 0;
    }

    if (path_is_dir(olddir)) {
        printf("\n%s==>%s Changes for %s%s%s\n", C_(C_YELLOW), C_(C_RESET),
               C_(C_BOLD), pkg, C_(C_RESET));
        int changed = 0;
        if (diff_file(olddir, newdir, "PKGBUILD") > 0)
            changed = 1;
        DIR *d = opendir(newdir);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d))) {
                if (!has_suffix(e->d_name, ".install"))
                    continue;
                if (diff_file(olddir, newdir, e->d_name) > 0)
                    changed = 1;
            }
            closedir(d);
        }
        if (!changed)
            printf("  (no changes to PKGBUILD / .install files)\n");
    } else {
        printf("\n%s==>%s PKGBUILD for %s%s%s\n", C_(C_YELLOW), C_(C_RESET),
               C_(C_BOLD), pkg, C_(C_RESET));
        print_file(np);
        printf("\n");
    }

    char msg[256];
    snprintf(msg, sizeof msg, "Build %s?", pkg);
    return confirm("%s", msg);
}

/* 0 = built, 1 = failed, 2 = cancelled */
static int build_one(const char *pkg)
{
    const char *cache = cache_dir_checked();
    if (!cache)
        return 1;

    char dst[PATH_MAX], tmp[PATH_MAX];
    if (snprintf(dst, sizeof dst, "%s/%s", cache, pkg) >= (int)sizeof dst ||
        snprintf(tmp, sizeof tmp, "%s/.%s.tmp", cache, pkg) >= (int)sizeof tmp) {
        fprintf(stderr, "cay: path too long for %s\n", pkg);
        return 1;
    }

    rmrf(tmp);
    printf("%s==>%s Fetching %s%s%s\n", C_(C_CYAN), C_(C_RESET), C_(C_BOLD),
           pkg, C_(C_RESET));
    if (cay_clone(pkg, tmp)) {
        rmrf(tmp);
        return 1;
    }

    if (!cay_noconfirm && !cay_noreview && !review_pkg(pkg, tmp, dst)) {
        rmrf(tmp);
        printf("cay: %s: cancelled\n", pkg);
        return 2;
    }

    rmrf(dst);
    if (rename(tmp, dst)) {
        perror("cay: rename");
        rmrf(tmp);
        return 1;
    }

    printf("%s==>%s Building %s%s%s\n", C_(C_CYAN), C_(C_RESET), C_(C_BOLD),
           pkg, C_(C_RESET));
    if (run_makepkg(dst, cay_noconfirm)) {
        fprintf(stderr, "cay: %s: build failed\n", pkg);
        return 1;
    }
    return 0;
}

static int cmd_install(char **names, int n)
{
    for (int i = 0; i < n; i++) {
        if (!valid_pkgname(names[i])) {
            fprintf(stderr, "cay: invalid package name: %s\n", names[i]);
            return 1;
        }
    }

    if (cay_dryrun) {
        aurpkg *pkgs = NULL;
        int count = 0;
        if (aur_lookup(names, n, &pkgs, &count) < 0)
            return 1;
        int missing = 0;
        for (int i = 0; i < n; i++) {
            aurpkg *p = aur_find(pkgs, count, names[i]);
            if (!p) {
                fprintf(stderr, "cay: package not found: %s\n", names[i]);
                missing = 1;
                continue;
            }
            printf("%s==>%s would install %s%s %s%s\n", C_(C_CYAN), C_(C_RESET),
                   C_(C_BOLD), p->name, p->version ? p->version : "?",
                   C_(C_RESET));
        }
        aurpkgs_free(pkgs, count);
        return missing ? 1 : 0;
    }

    int failed = 0, cancelled = 0;
    for (int i = 0; i < n; i++) {
        int r = build_one(names[i]);
        if (r == 1)
            failed++;
        else if (r == 2)
            cancelled++;
    }
    if (failed)
        fprintf(stderr, "cay: %d package(s) failed\n", failed);
    if (cancelled)
        fprintf(stderr, "cay: %d package(s) cancelled\n", cancelled);
    return failed ? 1 : 0;
}

static int cmd_download(char **names, int n)
{
    int failed = 0;
    for (int i = 0; i < n; i++) {
        if (!valid_pkgname(names[i])) {
            fprintf(stderr, "cay: invalid package name: %s\n", names[i]);
            failed = 1;
            continue;
        }
        if (path_exists(names[i])) {
            fprintf(stderr, "cay: %s already exists, refusing to overwrite\n",
                    names[i]);
            failed = 1;
            continue;
        }
        if (cay_dryrun) {
            printf("cay: would download %s to ./%s\n", names[i], names[i]);
            continue;
        }
        printf("%s==>%s Downloading %s%s%s\n", C_(C_CYAN), C_(C_RESET),
               C_(C_BOLD), names[i], C_(C_RESET));
        if (cay_clone(names[i], names[i]))
            failed = 1;
    }
    return failed ? 1 : 0;
}

static int cmd_remove(char **names, int n)
{
    for (int i = 0; i < n; i++) {
        if (!valid_pkgname(names[i])) {
            fprintf(stderr, "cay: invalid package name: %s\n", names[i]);
            return 1;
        }
    }

    int missing = 0;
    for (int i = 0; i < n; i++) {
        char *argv[] = {"pacman", "-Q", names[i], NULL};
        int st = 0;
        char *out = run_capture(argv, &st);
        free(out);
        if (st != 0) {
            fprintf(stderr, "cay: package not installed: %s\n", names[i]);
            missing = 1;
        }
    }
    if (missing)
        return 1;

    if (cay_dryrun) {
        printf("cay: would run: sudo pacman -Rns%s", cay_noconfirm ? " --noconfirm" : "");
        for (int i = 0; i < n; i++)
            printf(" %s", names[i]);
        printf("\n");
        return 0;
    }

    char **argv = calloc((size_t)n + 5, sizeof *argv);
    if (!argv) {
        fprintf(stderr, "cay: out of memory\n");
        return 1;
    }
    int k = 0;
    argv[k++] = "sudo";
    argv[k++] = "pacman";
    argv[k++] = "-Rns";
    if (cay_noconfirm)
        argv[k++] = "--noconfirm";
    for (int i = 0; i < n; i++)
        argv[k++] = names[i];
    argv[k] = NULL;

    int st = spawn(argv);
    free(argv);
    return st ? 1 : 0;
}

static int cmd_query(void)
{
    char *argv[] = {"pacman", "-Qm", NULL};
    int st = spawn(argv);
    /* pacman exits 1 when no foreign packages are installed */
    return st == 1 ? 0 : st;
}

static int cmd_clean(void)
{
    const char *cache = cay_cache_dir();
    const char *home = getenv("HOME");

    if (!*cache || !strcmp(cache, "/") || !strcmp(cache, ".") ||
        !strcmp(cache, "..") || (home && *home && !strcmp(cache, home))) {
        fprintf(stderr, "cay: refusing to remove suspicious cache path: %s\n",
                cache);
        return 1;
    }
    if (!path_exists(cache)) {
        printf("cay: cache is empty (%s)\n", cache);
        return 0;
    }
    if (cay_dryrun) {
        printf("cay: would remove %s\n", cache);
        return 0;
    }
    if (!confirm("Remove %s?", cache))
        return 1;
    rmrf(cache);
    printf("cay: cache cleaned (%s)\n", cache);
    return 0;
}

struct localpkg {
    char *name;
    char *version;
};

static void free_locals(struct localpkg *v, int n)
{
    if (!v)
        return;
    for (int i = 0; i < n; i++) {
        free(v[i].name);
        free(v[i].version);
    }
    free(v);
}

static int cmd_update(void)
{
    int st = 0;
    char *argv[] = {"pacman", "-Qm", NULL};
    char *out = run_capture(argv, &st);
    if (!out) {
        fprintf(stderr, "cay: failed to run pacman -Qm\n");
        return 1;
    }
    if (st != 0) {
        printf("cay: no foreign packages installed\n");
        free(out);
        return 0;
    }

    struct localpkg *locals = NULL;
    int n = 0;
    char *save = NULL;
    for (char *line = strtok_r(out, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        char *sp = strchr(line, ' ');
        if (!sp)
            continue;
        *sp = '\0';

        struct localpkg *nl = realloc(locals, (size_t)(n + 1) * sizeof *nl);
        if (!nl) {
            fprintf(stderr, "cay: out of memory\n");
            free_locals(locals, n);
            free(out);
            return 1;
        }
        locals = nl;
        locals[n].name = strdup(line);
        locals[n].version = strdup(sp + 1);
        if (!locals[n].name || !locals[n].version) {
            fprintf(stderr, "cay: out of memory\n");
            free(locals[n].name);
            free(locals[n].version);
            free_locals(locals, n);
            free(out);
            return 1;
        }
        n++;
    }
    free(out);

    if (n == 0) {
        printf("cay: no foreign packages installed\n");
        free_locals(locals, n);
        return 0;
    }

    printf("%s==>%s Checking %d AUR package(s)...\n", C_(C_CYAN), C_(C_RESET), n);
    fflush(stdout);

    char **qnames = malloc((size_t)n * sizeof *qnames);
    if (!qnames) {
        fprintf(stderr, "cay: out of memory\n");
        free_locals(locals, n);
        return 1;
    }
    for (int i = 0; i < n; i++)
        qnames[i] = locals[i].name;

    aurpkg *pkgs = NULL;
    int count = 0;
    if (aur_lookup(qnames, n, &pkgs, &count) < 0) {
        free(qnames);
        free_locals(locals, n);
        return 1;
    }
    free(qnames);

    int *outdated = calloc((size_t)n, sizeof *outdated);
    if (!outdated) {
        fprintf(stderr, "cay: out of memory\n");
        aurpkgs_free(pkgs, count);
        free_locals(locals, n);
        return 1;
    }

    int nout = 0, nmissing = 0;
    for (int i = 0; i < n; i++) {
        aurpkg *p = aur_find(pkgs, count, locals[i].name);
        if (!p) {
            /* split packages such as foo-debug have no own AUR entry */
            nmissing++;
            continue;
        }
        if (strcmp(locals[i].version, p->version)) {
            printf("  %s%s%s %s -> %s%s%s\n", C_(C_BOLD), locals[i].name,
                   C_(C_RESET), locals[i].version, C_(C_GREEN), p->version,
                   C_(C_RESET));
            outdated[nout++] = i;
        }
    }
    if (nmissing)
        printf("%s==>%s %d package(s) not found in AUR (split/debug packages skipped)\n",
               C_(C_YELLOW), C_(C_RESET), nmissing);

    int rc = 0;
    if (nout == 0) {
        printf("cay: everything is up to date\n");
    } else if (cay_dryrun) {
        printf("cay: would upgrade %d package(s)\n", nout);
    } else {
        char msg[128];
        snprintf(msg, sizeof msg, "Upgrade %d package(s)?", nout);
        if (!confirm("%s", msg)) {
            rc = 1;
        } else {
            int failed = 0, cancelled = 0;
            for (int k = 0; k < nout; k++) {
                int r = build_one(locals[outdated[k]].name);
                if (r == 1)
                    failed++;
                else if (r == 2)
                    cancelled++;
            }
            if (failed)
                fprintf(stderr, "cay: %d package(s) failed\n", failed);
            if (cancelled)
                fprintf(stderr, "cay: %d package(s) cancelled\n", cancelled);
            rc = failed ? 1 : 0;
        }
    }

    free(outdated);
    aurpkgs_free(pkgs, count);
    free_locals(locals, n);
    return rc;
}

int main(int argc, char **argv)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    setvbuf(stdout, NULL, _IOLBF, 0);
    cay_color = isatty(STDOUT_FILENO) && !getenv("NO_COLOR");

    if (argc < 2) {
        usage(stderr);
        return 1;
    }

    cli c;
    memset(&c, 0, sizeof c);
    c.args = calloc((size_t)argc, sizeof *c.args);
    if (!c.args)
        return 1;

    int dashdash = 0;
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (dashdash) {
            c.args[c.nargs++] = a;
            continue;
        }
        if (!strcmp(a, "--")) {
            dashdash = 1;
            continue;
        }
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            usage(stdout);
            return 0;
        }
        if (!strcmp(a, "--version") || !strcmp(a, "-V")) {
            printf("cay %s\n", CAY_VERSION);
            return 0;
        }
        if (!strcmp(a, "--noconfirm")) {
            cay_noconfirm = 1;
            continue;
        }
        if (!strcmp(a, "--no-review")) {
            cay_noreview = 1;
            continue;
        }
        if (!strcmp(a, "--dry-run")) {
            cay_dryrun = 1;
            continue;
        }
        if (!strncmp(a, "--", 2)) {
            fprintf(stderr, "cay: unknown option: %s\n", a);
            usage(stderr);
            return 1;
        }
        if (!strcmp(a, "-")) {
            fprintf(stderr, "cay: unknown option: -\n");
            usage(stderr);
            return 1;
        }
        if (a[0] == '-' && a[1]) {
            if (c.op) {
                fprintf(stderr, "cay: only one operation may be used at a time\n");
                return 1;
            }
            c.op = a[1];
            snprintf(c.mods, sizeof c.mods, "%s", a + 2);
            continue;
        }
        if (!c.op) {
            if (!strcmp(a, "search")) {
                c.op = 'S';
                strcpy(c.mods, "s");
                continue;
            }
            if (!strcmp(a, "info")) {
                c.op = 'S';
                strcpy(c.mods, "i");
                continue;
            }
            if (!strcmp(a, "install")) {
                c.op = 'S';
                continue;
            }
            if (!strcmp(a, "update") || !strcmp(a, "upgrade")) {
                c.op = 'S';
                strcpy(c.mods, "yu");
                continue;
            }
            if (!strcmp(a, "uninstall") || !strcmp(a, "remove")) {
                c.op = 'R';
                continue;
            }
            if (!strcmp(a, "query") || !strcmp(a, "list")) {
                c.op = 'Q';
                continue;
            }
            if (!strcmp(a, "clean")) {
                c.op = 'S';
                strcpy(c.mods, "c");
                continue;
            }
            c.op = 'S';
        }
        c.args[c.nargs++] = a;
    }

    if (!c.op) {
        if (c.nargs) {
            c.op = 'S'; /* package names after "--" default to install */
        } else {
            usage(stderr);
            return 1;
        }
    }

    if (getuid() == 0) {
        fprintf(stderr, "cay: refusing to run as root (makepkg does not allow it)\n");
        return 1;
    }

    if (c.op == 'S') {
        int s = 0, i = 0, y = 0, u = 0, cl = 0;
        for (char *m = c.mods; *m; m++) {
            switch (*m) {
            case 's': s = 1; break;
            case 'i': i = 1; break;
            case 'y': y = 1; break;
            case 'u': u = 1; break;
            case 'c': cl = 1; break;
            default:
                fprintf(stderr, "cay: unknown modifier: -%c\n", *m);
                usage(stderr);
                return 1;
            }
        }
        if (s + i + cl > 1 || (s + i + cl > 0 && (y || u))) {
            fprintf(stderr, "cay: conflicting operation options: -%s\n", c.mods);
            return 1;
        }
        if (y != u) {
            fprintf(stderr, "cay: partial upgrades are not supported; use -Syu\n");
            return 1;
        }
        if (cl) {
            if (c.nargs) {
                fprintf(stderr, "cay: -Sc takes no package names\n");
                return 1;
            }
            return cmd_clean();
        }
        if (s) {
            if (!c.nargs) {
                fprintf(stderr, "usage: cay -Ss <keyword>...\n");
                return 1;
            }
            return aur_search(c.args, c.nargs);
        }
        if (i) {
            if (!c.nargs) {
                fprintf(stderr, "usage: cay -Si <package>...\n");
                return 1;
            }
            return aur_info(c.args, c.nargs);
        }
        if (y || u) {
            if (c.nargs) {
                fprintf(stderr, "cay: -Syu takes no package names (use cay -S <pkg>)\n");
                return 1;
            }
            return cmd_update();
        }
        if (!c.nargs) {
            fprintf(stderr, "usage: cay -S <package>...\n");
            return 1;
        }
        return cmd_install(c.args, c.nargs);
    }

    if (c.op == 'G') {
        if (*c.mods) {
            fprintf(stderr, "cay: unknown modifier for -G: %s\n", c.mods);
            return 1;
        }
        if (!c.nargs) {
            fprintf(stderr, "usage: cay -G <package>...\n");
            return 1;
        }
        return cmd_download(c.args, c.nargs);
    }

    if (c.op == 'R') {
        for (char *m = c.mods; *m; m++) {
            if (*m != 'n' && *m != 's') {
                fprintf(stderr, "cay: unknown modifier for -R: -%c\n", *m);
                return 1;
            }
        }
        if (!c.nargs) {
            fprintf(stderr, "usage: cay -R <package>...\n");
            return 1;
        }
        return cmd_remove(c.args, c.nargs);
    }

    if (c.op == 'Q') {
        if (*c.mods || c.nargs) {
            fprintf(stderr, "usage: cay -Q\n");
            return 1;
        }
        return cmd_query();
    }

    fprintf(stderr, "cay: unknown operation: -%c\n", c.op);
    usage(stderr);
    return 1;
}
