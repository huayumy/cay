#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cay.h"

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p))
        p++;
    return p;
}

static const char *skip_string(const char *p)
{
    if (*p != '"')
        return p;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1])
            p++;
        p++;
    }
    if (*p == '"')
        p++;
    return p;
}

static const char *skip_value(const char *p)
{
    p = skip_ws(p);
    if (*p == '"')
        return skip_string(p);
    if (*p == '{' || *p == '[') {
        char open = *p;
        char close = (open == '{') ? '}' : ']';
        int depth = 0;
        while (*p) {
            if (*p == '"') {
                p = skip_string(p);
                continue;
            }
            if (*p == open) {
                depth++;
            } else if (*p == close) {
                if (--depth == 0)
                    return p + 1;
            }
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']')
        p++;
    return p;
}

const char *js_root(const char *json)
{
    if (!json)
        return NULL;
    const char *p = skip_ws(json);
    return *p == '{' ? p : NULL;
}

const char *js_obj_end(const char *obj)
{
    if (!obj || *obj != '{')
        return obj;
    int depth = 0;
    const char *p = obj;
    while (*p) {
        if (*p == '"') {
            p = skip_string(p);
            continue;
        }
        if (*p == '{') {
            depth++;
        } else if (*p == '}' && --depth == 0) {
            return p + 1;
        }
        p++;
    }
    return p;
}

const char *js_obj_get(const char *obj, const char *obj_end, const char *key)
{
    if (!obj || *obj != '{')
        return NULL;

    const char *p = obj + 1;
    while (p < obj_end) {
        p = skip_ws(p);
        if (*p == '}')
            break;
        if (*p == ',')
            p = skip_ws(p + 1);
        if (*p != '"')
            break;

        char *k = js_str_at(p);
        if (!k)
            break;
        const char *q = skip_string(p);
        q = skip_ws(q);
        if (*q != ':') {
            free(k);
            break;
        }
        q = skip_ws(q + 1);
        if (!strcmp(k, key)) {
            free(k);
            return q;
        }
        free(k);
        p = skip_value(q);
    }
    return NULL;
}

static unsigned hex4(const char *p)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9')
            v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f')
            v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            v |= (unsigned)(c - 'A' + 10);
    }
    return v;
}

static size_t put_utf8(char *out, unsigned v)
{
    if (v < 0x80) {
        out[0] = (char)v;
        return 1;
    }
    if (v < 0x800) {
        out[0] = (char)(0xC0 | (v >> 6));
        out[1] = (char)(0x80 | (v & 0x3F));
        return 2;
    }
    if (v < 0x10000) {
        out[0] = (char)(0xE0 | (v >> 12));
        out[1] = (char)(0x80 | ((v >> 6) & 0x3F));
        out[2] = (char)(0x80 | (v & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (v >> 18));
    out[1] = (char)(0x80 | ((v >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((v >> 6) & 0x3F));
    out[3] = (char)(0x80 | (v & 0x3F));
    return 4;
}

char *js_str_at(const char *p)
{
    if (!p || *p != '"')
        return NULL;
    p++;

    /* decoded output is never longer than the escaped input */
    size_t cap = strlen(p) + 1;
    char *out = malloc(cap);
    if (!out)
        return NULL;

    size_t n = 0;
    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p;
        if (c == '\\') {
            p++;
            switch (*p) {
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'u': {
                unsigned v = hex4(p + 1);
                if (v >= 0xD800 && v <= 0xDBFF && p[5] == '\\' && p[6] == 'u') {
                    unsigned lo = hex4(p + 7);
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
                        p += 10;
                    } else {
                        p += 4;
                    }
                } else {
                    p += 4;
                }
                n += put_utf8(out + n, v);
                p++;
                continue;
            }
            case '0': c = '\0'; break;
            default: c = (unsigned char)*p; break;
            }
            p++;
        } else {
            p++;
        }
        out[n++] = (char)c;
    }
    out[n] = '\0';
    return out;
}

double js_num_at(const char *p)
{
    if (!p)
        return NAN;
    p = skip_ws(p);
    if (!strncmp(p, "null", 4))
        return NAN;
    char *end = NULL;
    double v = strtod(p, &end);
    if (end == p)
        return NAN;
    return v;
}

void js_iter_init(jsiter *it, const char *arr)
{
    it->p = arr + 1;
}

const char *js_iter_obj(jsiter *it, const char **end)
{
    const char *p = skip_ws(it->p);
    while (*p == ',')
        p = skip_ws(p + 1);
    if (!*p || *p == ']') {
        it->p = p;
        return NULL;
    }
    if (*p != '{') {
        it->p = skip_value(p);
        return NULL;
    }
    const char *e = js_obj_end(p);
    it->p = e;
    if (end)
        *end = e;
    return p;
}
