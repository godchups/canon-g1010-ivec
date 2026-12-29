/* Small JSON reader/writer, enough for the profile and margin tools. */
#include "json.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 64

struct json *json_new(enum jtype type, const char *str)
{
    struct json *v = xrealloc(NULL, sizeof *v);
    memset(v, 0, sizeof *v);
    v->type = type;
    v->str = str ? xstrdup(str) : NULL;
    return v;
}

void json_add(struct json *parent, const char *key, struct json *value)
{
    if (key) {
        value->key = xstrdup(key);
        for (size_t i = 0; i < parent->n; i++)
            if (!strcmp(parent->item[i]->key, key)) {
                parent->item[i] = value;
                return;
            }
    }
    parent->item = xrealloc(parent->item, (parent->n + 1) * sizeof *parent->item);
    parent->item[parent->n++] = value;
}

struct json *json_get(const struct json *obj, const char *key)
{
    if (!obj || obj->type != J_OBJ)
        return NULL;
    for (size_t i = 0; i < obj->n; i++)
        if (!strcmp(obj->item[i]->key, key))
            return obj->item[i];
    return NULL;
}

static void ws(const char **p)
{
    while (**p && strchr(" \t\r\n", **p))
        (*p)++;
}

static unsigned hex4(const char **p)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        int c = (unsigned char)*(*p)++;
        if (c >= '0' && c <= '9') v = v * 16 + (unsigned)(c - '0');
        else if ((c | 32) >= 'a' && (c | 32) <= 'f') v = v * 16 + (unsigned)((c | 32) - 'a' + 10);
        else die("bad \\u escape in JSON");
    }
    return v;
}

static char *put_utf8(char *o, unsigned c)
{
    if (c < 0x80) {
        *o++ = (char)c;
    } else if (c < 0x800) {
        *o++ = (char)(0xC0 | c >> 6);
        *o++ = (char)(0x80 | (c & 63));
    } else if (c < 0x10000) {
        *o++ = (char)(0xE0 | c >> 12);
        *o++ = (char)(0x80 | (c >> 6 & 63));
        *o++ = (char)(0x80 | (c & 63));
    } else {
        *o++ = (char)(0xF0 | c >> 18);
        *o++ = (char)(0x80 | (c >> 12 & 63));
        *o++ = (char)(0x80 | (c >> 6 & 63));
        *o++ = (char)(0x80 | (c & 63));
    }
    return o;
}

static char *string(const char **p)
{
    if (*(*p)++ != '"')
        die("expected string in JSON");
    char *out = xrealloc(NULL, strlen(*p) + 1), *o = out;
    while (**p != '"') {
        if (!**p)
            die("unterminated string in JSON");
        if (**p != '\\') {
            *o++ = *(*p)++;
            continue;
        }
        (*p)++;
        char c = *(*p)++;
        switch (c) {
        case 'n': *o++ = '\n'; break;
        case 't': *o++ = '\t'; break;
        case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case '"': case '\\': case '/': *o++ = c; break;
        case 'u': {
            unsigned u = hex4(p);
            if (u >= 0xD800 && u < 0xDC00 && (*p)[0] == '\\' && (*p)[1] == 'u') {
                *p += 2;
                unsigned lo = hex4(p);
                if (lo < 0xDC00 || lo >= 0xE000)
                    die("bad surrogate pair in JSON");
                u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
            }
            o = put_utf8(o, u);
            break;
        }
        default: die("bad escape in JSON");
        }
    }
    (*p)++;
    *o = '\0';
    return out;
}

static struct json *value(const char **p, int depth)
{
    if (depth > MAX_DEPTH)
        die("JSON nested too deeply");
    ws(p);
    if (**p == '{' || **p == '[') {
        int obj = **p == '{';
        char end = obj ? '}' : ']';
        struct json *v = json_new(obj ? J_OBJ : J_ARR, NULL);
        (*p)++;
        ws(p);
        if (**p == end) {
            (*p)++;
            return v;
        }
        for (;;) {
            char *key = NULL;
            if (obj) {
                ws(p);
                key = string(p);
                ws(p);
                if (*(*p)++ != ':')
                    die("expected ':' in JSON");
            }
            json_add(v, key, value(p, depth + 1));
            free(key);
            ws(p);
            char c = *(*p)++;
            if (c == end)
                return v;
            if (c != ',')
                die("expected ',' in JSON");
        }
    }
    if (**p == '"') {
        struct json *v = json_new(J_STR, NULL);
        v->str = string(p);
        return v;
    }
    size_t n = strcspn(*p, ",]} \t\r\n");
    if (!n || n > 63)
        die("bad value in JSON");
    char word[64];
    memcpy(word, *p, n);
    word[n] = '\0';
    *p += n;
    if (!strcmp(word, "null"))
        return json_new(J_NULL, word);
    if (!strcmp(word, "true") || !strcmp(word, "false"))
        return json_new(J_BOOL, word);
    char *end;
    strtod(word, &end);
    if (*end)
        die("bad value in JSON: %s", word);
    return json_new(J_NUM, word);
}

struct json *json_load(const char *path)
{
    char *text = read_text(path);
    const char *p = text;
    struct json *v = value(&p, 0);
    ws(&p);
    if (*p)
        die("%s: trailing data after JSON", path);
    free(text);
    return v;
}

/* Write an escaped string; non-ASCII becomes \uXXXX. */
static void dump_str(FILE *f, const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    fputc('"', f);
    while (*p) {
        unsigned c = *p++;
        if (c >= 0x80) {
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3Fu >> more;
            while (more-- && *p)
                c = c << 6 | (*p++ & 63);
        }
        if (c == '"' || c == '\\') fprintf(f, "\\%c", c);
        else if (c == '\n') fputs("\\n", f);
        else if (c == '\t') fputs("\\t", f);
        else if (c == '\r') fputs("\\r", f);
        else if (c >= 0x10000)
            fprintf(f, "\\u%04x\\u%04x", 0xD800 + ((c - 0x10000) >> 10),
                    0xDC00 + ((c - 0x10000) & 0x3FF));
        else if (c < 32 || c >= 127) fprintf(f, "\\u%04x", c);
        else fputc((int)c, f);
    }
    fputc('"', f);
}

static void dump(FILE *f, const struct json *v, int depth)
{
    if (v->type == J_STR) {
        dump_str(f, v->str);
    } else if (v->type != J_ARR && v->type != J_OBJ) {
        fputs(v->str, f);
    } else {
        int obj = v->type == J_OBJ;
        fputc(obj ? '{' : '[', f);
        for (size_t i = 0; i < v->n; i++) {
            fprintf(f, "%s\n%*s", i ? "," : "", depth + 1, "");
            if (obj) {
                dump_str(f, v->item[i]->key);
                fputs(": ", f);
            }
            dump(f, v->item[i], depth + 1);
        }
        if (v->n)
            fprintf(f, "\n%*s", depth, "");
        fputc(obj ? '}' : ']', f);
    }
}

void json_dump(FILE *f, const struct json *v)
{
    dump(f, v, 0);
}
