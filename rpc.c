#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cay.h"

static char *field_str(const char *obj, const char *end, const char *key)
{
    const char *v = js_obj_get(obj, end, key);
    return v ? js_str_at(v) : NULL;
}

static double field_num(const char *obj, const char *end, const char *key)
{
    const char *v = js_obj_get(obj, end, key);
    return v ? js_num_at(v) : NAN;
}

static void fmt_time(double t, char *buf, size_t n)
{
    if (isnan(t) || t <= 0) {
        snprintf(buf, n, "unknown");
        return;
    }
    time_t tt = (time_t)t;
    struct tm tm;
    if (!localtime_r(&tt, &tm) || !strftime(buf, n, "%Y-%m-%d %H:%M", &tm))
        snprintf(buf, n, "unknown");
}

static void put_clean(const char *s)
{
    if (!s) {
        printf("(none)");
        return;
    }
    for (const char *p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        putchar((c == '\n' || c == '\r' || c == '\t') ? ' ' : (int)c);
    }
}

static int load_pkgs(const char *json, aurpkg **out, int *count)
{
    const char *root = js_root(json);
    if (!root) {
        fprintf(stderr, "cay: invalid response from AUR\n");
        return -1;
    }
    const char *root_end = js_obj_end(root);
    double rcount = field_num(root, root_end, "resultcount");
    const char *arr = js_obj_get(root, root_end, "results");

    aurpkg *pkgs = NULL;
    int n = 0, cap = 0;
    if (arr && *arr == '[') {
        jsiter it;
        js_iter_init(&it, arr);
        const char *end = NULL;
        const char *obj = NULL;
        while ((obj = js_iter_obj(&it, &end))) {
            if (n == cap) {
                int ncap = cap ? cap * 2 : 8;
                aurpkg *t = realloc(pkgs, (size_t)ncap * sizeof *t);
                if (!t)
                    break;
                pkgs = t;
                cap = ncap;
            }
            aurpkg *p = &pkgs[n];
            memset(p, 0, sizeof *p);
            p->name = field_str(obj, end, "Name");
            p->version = field_str(obj, end, "Version");
            p->desc = field_str(obj, end, "Description");
            p->maintainer = field_str(obj, end, "Maintainer");
            p->url = field_str(obj, end, "URL");
            p->base = field_str(obj, end, "PackageBase");
            p->votes = field_num(obj, end, "NumVotes");
            p->popularity = field_num(obj, end, "Popularity");
            p->out_of_date = field_num(obj, end, "OutOfDate");
            p->modified = field_num(obj, end, "LastModified");
            n++;
        }
    }

    *out = pkgs;
    *count = n;
    if (isnan(rcount))
        return n > 0 ? 0 : -1;
    return (int)rcount;
}

void aurpkg_free(aurpkg *p)
{
    if (!p)
        return;
    free(p->name);
    free(p->version);
    free(p->desc);
    free(p->maintainer);
    free(p->url);
    free(p->base);
    memset(p, 0, sizeof *p);
}

void aurpkgs_free(aurpkg *p, int n)
{
    if (!p)
        return;
    for (int i = 0; i < n; i++)
        aurpkg_free(&p[i]);
    free(p);
}

aurpkg *aur_find(aurpkg *pkgs, int n, const char *name)
{
    for (int i = 0; i < n; i++) {
        if (pkgs[i].name && !strcmp(pkgs[i].name, name))
            return &pkgs[i];
    }
    return NULL;
}

int aur_lookup(char *const *pkgs, int npkg, aurpkg **out, int *count)
{
    *out = NULL;
    *count = 0;
    if (npkg <= 0)
        return 0;

    char *json = aur_rpc_call("info", pkgs, npkg, 1);
    if (!json)
        return -1;
    int rc = load_pkgs(json, out, count);
    free(json);
    if (rc < 0) {
        aurpkgs_free(*out, *count);
        *out = NULL;
        *count = 0;
        return -1;
    }
    return rc;
}

int aur_search(char *const *kw, int nkw)
{
    char *json = aur_rpc_call("search", kw, nkw, 0);
    if (!json)
        return 1;

    aurpkg *pkgs = NULL;
    int n = 0;
    int rc = load_pkgs(json, &pkgs, &n);
    free(json);
    if (rc < 0)
        return 1;

    if (n == 0) {
        printf("cay: no results found\n");
        aurpkgs_free(pkgs, n);
        return 0;
    }

    printf("%s%d%s result(s)\n", C_(C_BOLD), rc, C_(C_RESET));
    for (int i = 0; i < n; i++) {
        aurpkg *p = &pkgs[i];
        printf("\n%saur/%s%s %s%s%s", C_(C_CYAN),
               p->name ? p->name : "?", C_(C_RESET),
               C_(C_GREEN), p->version ? p->version : "?", C_(C_RESET));
        if (!isnan(p->votes))
            printf(" %s(votes %.0f, popularity %.2f)%s", C_(C_DIM),
                   p->votes, isnan(p->popularity) ? 0.0 : p->popularity,
                   C_(C_RESET));
        printf("\n    ");
        put_clean(p->desc);
        printf("\n");
    }
    printf("\n");
    aurpkgs_free(pkgs, n);
    return 0;
}

static void print_info(const aurpkg *p)
{
    char modified[64] = "unknown";
    char ood[64] = "unknown";
    fmt_time(p->modified, modified, sizeof modified);
    fmt_time(p->out_of_date, ood, sizeof ood);

    printf("%s%s%s\n", C_(C_BOLD), p->name ? p->name : "?", C_(C_RESET));
    printf("  %-14s %s\n", "Version:", p->version ? p->version : "?");
    printf("  %-14s ", "Description:");
    put_clean(p->desc);
    printf("\n");
    printf("  %-14s %s\n", "Maintainer:",
           p->maintainer ? p->maintainer : "(orphan)");
    printf("  %-14s %.0f\n", "Votes:", isnan(p->votes) ? 0.0 : p->votes);
    printf("  %-14s %.2f\n", "Popularity:",
           isnan(p->popularity) ? 0.0 : p->popularity);
    printf("  %-14s %s\n", "Package base:", p->base ? p->base : "?");
    printf("  %-14s %s\n", "Upstream URL:", p->url ? p->url : "none");
    printf("  %-14s %s/packages/%s\n", "AUR URL:", aur_base(),
           p->name ? p->name : "");
    printf("  %-14s %s\n", "Last modified:", modified);
    if (isnan(p->out_of_date))
        printf("  %-14s %sno%s\n", "Out of date:", C_(C_GREEN), C_(C_RESET));
    else
        printf("  %-14s %s%s%s\n", "Out of date:", C_(C_RED), ood,
               C_(C_RESET));
}

int aur_info(char *const *pkgs, int npkg)
{
    aurpkg *list = NULL;
    int n = 0;
    if (aur_lookup(pkgs, npkg, &list, &n) < 0)
        return 1;

    int missing = 0, printed = 0;
    for (int i = 0; i < npkg; i++) {
        aurpkg *p = aur_find(list, n, pkgs[i]);
        if (!p) {
            fprintf(stderr, "cay: package not found: %s\n", pkgs[i]);
            missing = 1;
            continue;
        }
        if (printed++)
            printf("\n");
        print_info(p);
    }
    aurpkgs_free(list, n);
    return missing ? 1 : 0;
}
