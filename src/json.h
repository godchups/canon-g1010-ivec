#ifndef JSON_H
#define JSON_H
#include <stddef.h>
#include <stdio.h>

enum jtype { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };

struct json {
    enum jtype type;
    char *str;              /* string value, or number/bool text as written */
    char *key;              /* set when this is an object member */
    struct json **item;
    size_t n;
};

struct json *json_load(const char *path);
struct json *json_new(enum jtype type, const char *str);
struct json *json_get(const struct json *obj, const char *key);   /* NULL if absent */
void json_add(struct json *parent, const char *key, struct json *value);
void json_dump(FILE *f, const struct json *v);                   /* 1-space indent */

#endif
