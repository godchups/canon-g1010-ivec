#define _DEFAULT_SOURCE
#include "util.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void die(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

void *xrealloc(void *p, size_t n)
{
    p = realloc(p, n ? n : 1);
    if (!p)
        die("out of memory");
    return p;
}

char *xstrdup(const char *s)
{
    size_t n = strlen(s) + 1;
    return memcpy(xrealloc(NULL, n), s, n);
}

char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        die("%s: %s", path, strerror(errno));
    char *buf = NULL;
    size_t len = 0, cap = 0, n;
    do {
        if (len + 4096 + 1 > cap)
            buf = xrealloc(buf, cap = cap * 2 + 8192);
        n = fread(buf + len, 1, 4096, f);
        len += n;
    } while (n);
    if (ferror(f))
        die("%s: read error", path);
    fclose(f);

    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == '\r') {
            if (i + 1 < len && buf[i + 1] == '\n')
                continue;
            buf[i] = '\n';
        }
        buf[j++] = buf[i];
    }
    buf[j] = '\0';
    return buf;
}

void lines_insert(struct lines *l, size_t at, const char *s)
{
    if (l->n == l->cap)
        l->v = xrealloc(l->v, (l->cap = l->cap * 2 + 64) * sizeof *l->v);
    memmove(l->v + at + 1, l->v + at, (l->n - at) * sizeof *l->v);
    l->v[at] = xstrdup(s);
    l->n++;
}

struct lines split_lines(char *text)
{
    struct lines l = { 0 };
    for (char *p = text; *p;) {
        char *e = strchr(p, '\n');
        if (e)
            *e = '\0';
        lines_insert(&l, l.n, p);
        if (!e)
            break;
        p = e + 1;
    }
    return l;
}

void write_lines(const char *path, const struct lines *l)
{
    FILE *f = fopen(path, "w");
    if (!f)
        die("%s: %s", path, strerror(errno));
    for (size_t i = 0; i < l->n; i++)
        fprintf(f, "%s\n", l->v[i]);
    if (fclose(f))
        die("%s: write failed", path);
}

void backup(const char *path, const char *suffix)
{
    char dst[4096], buf[8192];
    if ((size_t)snprintf(dst, sizeof dst, "%s%s", path, suffix) >= sizeof dst)
        die("path too long");
    struct stat st;
    int in = open(path, O_RDONLY);
    if (in < 0 || fstat(in, &st))
        die("%s: %s", path, strerror(errno));
    int out = open(dst, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
    if (out < 0) {
        if (errno != EEXIST)
            die("%s: %s", dst, strerror(errno));
        close(in);
        return;                      /* keep the first, pristine backup */
    }
    ssize_t n;
    while ((n = read(in, buf, sizeof buf)) != 0) {
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out, buf + off, (size_t)(n - off));
            if (w < 0 && errno == EINTR)
                continue;
            if (w <= 0) {
                close(in);
                close(out);
                unlink(dst);
                die("%s: write failed", dst);
            }
            off += w;
        }
    }
    if (n < 0) {
        close(out);
        close(in);
        unlink(dst);
        die("%s: backup failed", dst);
    }
    if (close(out)) {
        close(in);
        unlink(dst);
        die("%s: backup failed", dst);
    }
    close(in);
}
