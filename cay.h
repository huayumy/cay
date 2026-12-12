#ifndef CAY_H
#define CAY_H

#include <stddef.h>

#define CAY_VERSION "1.1.0"
#define CAY_AUR_URL "https://aur.archlinux.org"

/* ---- colors ---------------------------------------------------------- */
extern int cay_color;
#define C_(code) (cay_color ? (code) : "")
#define C_BOLD   "\033[1m"
#define C_DIM    "\033[2m"
#define C_CYAN   "\033[36m"
#define C_GREEN  "\033[32m"
#define C_YELLOW "\033[33m"
#define C_RED    "\033[31m"
#define C_RESET  "\033[0m"

/* ---- util.c ---------------------------------------------------------- */
extern int cay_noconfirm;
extern int cay_noreview;
extern int cay_dryrun;

const char *cay_cache_dir(void);
int mkdir_p(const char *path);
void rmrf(const char *path);
int valid_pkgname(const char *name);
int path_is_dir(const char *path);
int path_exists(const char *path);
int file_exists(const char *path);
int confirm(const char *fmt, ...);
int spawn(char *const argv[]);
char *run_capture(char *const argv[], int *status);
void print_file(const char *path);

/* ---- json.c ---------------------------------------------------------- */
const char *js_root(const char *json);
const char *js_obj_end(const char *obj);
const char *js_obj_get(const char *obj, const char *obj_end, const char *key);
char *js_str_at(const char *p);
double js_num_at(const char *p);

typedef struct { const char *p; } jsiter;
void js_iter_init(jsiter *it, const char *arr);
const char *js_iter_obj(jsiter *it, const char **end);

/* ---- aur.c (HTTP + RPC) ---------------------------------------------- */
const char *aur_base(void);
char *http_get(const char *url, long *status);
char *http_post(const char *url, const char *body, long *status);
char *aur_escape(const char *s);
char *aur_rpc_call(const char *type, char *const *args, int n, int use_post);

/* ---- rpc.c (AUR JSON) ------------------------------------------------ */
typedef struct {
    char *name;
    char *version;
    char *desc;
    char *maintainer;
    char *url;
    char *base;
    double votes;
    double popularity;
    double out_of_date;
    double modified;
} aurpkg;

int aur_search(char *const *kw, int nkw);
int aur_info(char *const *pkgs, int npkg);
int aur_lookup(char *const *pkgs, int npkg, aurpkg **out, int *count);
aurpkg *aur_find(aurpkg *pkgs, int n, const char *name);
void aurpkg_free(aurpkg *p);
void aurpkgs_free(aurpkg *p, int n);

/* ---- git.c ----------------------------------------------------------- */
int cay_clone(const char *pkg, const char *dest);

/* ---- makepkg.c ------------------------------------------------------- */
int run_makepkg(const char *dir, int noconfirm);

#endif
