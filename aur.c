#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#include "cay.h"

struct buf {
    char *d;
    size_t n;
};

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *user)
{
    struct buf *b = user;
    size_t add = size * nmemb;
    if (size && add / size != nmemb)
        return 0;
    if (add > SIZE_MAX - b->n - 1)
        return 0;
    char *p = realloc(b->d, b->n + add + 1);
    if (!p)
        return 0;
    b->d = p;
    memcpy(b->d + b->n, ptr, add);
    b->n += add;
    b->d[b->n] = '\0';
    return add;
}

static char *request(const char *url, const char *post, long *status)
{
    CURL *c = curl_easy_init();
    if (!c)
        return NULL;

    struct buf b = {0};
    b.d = malloc(1);
    if (!b.d) {
        curl_easy_cleanup(c);
        return NULL;
    }
    b.d[0] = '\0';

    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, "Accept: application/json");

    curl_easy_setopt(c, CURLOPT_URL, url);
    /* AUR sits behind Anubis: requests without a User-Agent get an HTML
     * challenge page with HTTP 200, so always identify ourselves. */
    curl_easy_setopt(c, CURLOPT_USERAGENT, "cay/" CAY_VERSION " (AUR helper)");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 120L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    if (post) {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, post);
    }

    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);

    curl_slist_free_all(headers);
    curl_easy_cleanup(c);

    if (status)
        *status = code;
    if (rc != CURLE_OK) {
        fprintf(stderr, "cay: network error: %s\n", curl_easy_strerror(rc));
        free(b.d);
        return NULL;
    }
    return b.d;
}

char *http_get(const char *url, long *status)
{
    return request(url, NULL, status);
}

char *http_post(const char *url, const char *body, long *status)
{
    return request(url, body, status);
}

const char *aur_base(void)
{
    const char *s = getenv("CAY_AUR_URL");
    return (s && *s) ? s : CAY_AUR_URL;
}

char *aur_escape(const char *s)
{
    CURL *c = curl_easy_init();
    if (!c)
        return NULL;
    char *e = curl_easy_escape(c, s, 0);
    char *out = e ? strdup(e) : NULL;
    if (e)
        curl_free(e);
    curl_easy_cleanup(c);
    return out;
}

static char *join_args(char *const *args, int n)
{
    size_t cap = 1;
    for (int i = 0; i < n; i++)
        cap += strlen(args[i]) + 1;
    char *s = malloc(cap);
    if (!s)
        return NULL;
    size_t len = 0;
    for (int i = 0; i < n; i++) {
        if (i)
            s[len++] = ' ';
        size_t l = strlen(args[i]);
        memcpy(s + len, args[i], l);
        len += l;
    }
    s[len] = '\0';
    return s;
}

static char *form_body(const char *type, char *const *args, int n)
{
    size_t cap = 64;
    for (int i = 0; i < n; i++)
        cap += strlen(args[i]) * 3 + 16;

    char *body = malloc(cap);
    if (!body)
        return NULL;
    size_t len = (size_t)snprintf(body, cap, "v=5&type=%s", type);
    for (int i = 0; i < n; i++) {
        char *e = aur_escape(args[i]);
        if (!e) {
            free(body);
            return NULL;
        }
        len += (size_t)snprintf(body + len, cap - len, "&arg[]=%s", e);
        free(e);
    }
    return body;
}

char *aur_rpc_call(const char *type, char *const *args, int n, int use_post)
{
    char *url = NULL;
    char *body = NULL;

    if (use_post) {
        size_t cap = strlen(aur_base()) + 16;
        url = malloc(cap);
        if (url)
            snprintf(url, cap, "%s/rpc/", aur_base());
        body = form_body(type, args, n);
    } else {
        char *joined = join_args(args, n);
        if (joined) {
            char *esc = aur_escape(joined);
            free(joined);
            if (esc) {
                size_t cap = strlen(aur_base()) + strlen(type) + strlen(esc) + 48;
                url = malloc(cap);
                if (url)
                    snprintf(url, cap, "%s/rpc/?v=5&type=%s&arg=%s",
                             aur_base(), type, esc);
                free(esc);
            }
        }
    }

    if (!url || (use_post && !body)) {
        free(url);
        free(body);
        fprintf(stderr, "cay: out of memory\n");
        return NULL;
    }

    long status = 0;
    char *json = use_post ? http_post(url, body, &status)
                          : http_get(url, &status);
    free(url);
    free(body);
    if (!json)
        return NULL;

    if (status != 200) {
        fprintf(stderr, "cay: AUR returned HTTP %ld\n", status);
        free(json);
        return NULL;
    }

    const char *p = json;
    while (*p && isspace((unsigned char)*p))
        p++;
    if (*p != '{') {
        fprintf(stderr, "cay: AUR returned an unexpected response "
                        "(rate limited or blocked?)\n");
        free(json);
        return NULL;
    }
    return json;
}
