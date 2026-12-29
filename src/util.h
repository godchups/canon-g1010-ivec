#ifndef UTIL_H
#define UTIL_H
#include <stddef.h>

struct lines { char **v; size_t n, cap; };

void die(const char *fmt, ...);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *read_text(const char *path);                 /* whole file, CRLF -> LF */
struct lines split_lines(char *text);              /* modifies text */
void lines_insert(struct lines *l, size_t at, const char *s);
void write_lines(const char *path, const struct lines *l);
void backup(const char *path, const char *suffix); /* never overwrites a backup */

#endif
