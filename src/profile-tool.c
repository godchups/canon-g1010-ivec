/*
 * profile-tool - canon-ivec model profile for the G1010.
 *   profile-tool make TABLES.json "DEVICE_ID" OUT.json
 *   profile-tool add  MODELS.json MODEL.json
 */
#define _DEFAULT_SOURCE
#include "json.h"
#include "util.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RES 600

static const struct { const char *key, *name, *pwg; } PWG[] = {
    { "Letter", "Letter", "na_letter_8.5x11in" },
    { "Legal", "legal", "na_legal_8.5x14in" },
    { "A4", "A4", "iso_a4_210x297mm" },
    { "A5", "A5", "iso_a5_148x210mm" },
    { "B5", "B5", "jis_b5_182x257mm" },
    { "4x6", "4x6", "na_index-4x6_4x6in" },
    { "5x7", "5x7in", "na_5x7_5x7in" },
    { "8x10", "8x10", "custom_canon_203x254mm" },
    { "89x127mm", "l", "custom_canon_89x127mm" },
    { "127x127mm", "square127", "custom_canon_127x127mm" },
    { "Postcard", "Postcard", "jpn_hagaki_100x148mm" },
    { "DoublePostcard", "doublepostcard", "jpn_hagaki_200x148mm" },
    { "Env10", "envelop10p", "na_number-10_4.125x9.5in" },
    { "EnvDL", "envelopdlp", "iso_dl_110x220mm" },
};

/* name, label, IVEC media type */
static const char *MEDIA[][3] = {
    { "plain", "Plain Paper", "stationery" },
    { "glossygold", "Photo Paper Plus Glossy II", "custom-media-type-canon-3" },
    { "luster", "Photo Paper Pro Luster", "custom-media-type-canon-17" },
    { "semigloss", "Photo Paper Plus Semi-gloss", "custom-media-type-canon-6" },
    { "glossypaper", "Glossy Photo Paper", "custom-media-type-canon-14" },
    { "matte", "Matte Photo Paper", "custom-media-type-canon-15" },
    { "photopaper", "Other Photo Paper", "photographic" },
    { "envelope", "Envelope", "custom-media-type-canon-18" },
    { "ijpostcard", "Ink Jet Hagaki", "custom-media-type-canon-11" },
    { "postcard", "Hagaki", "custom-media-type-canon-12" },
    { "highres", "High Resolution Paper", "custom-media-type-canon-9" },
};

static struct json *str(const char *s) { return json_new(J_STR, s); }
static struct json *yes(void) { return json_new(J_BOOL, "true"); }
static struct json *no(void) { return json_new(J_BOOL, "false"); }

static struct json *num(long v)
{
    char b[32];
    snprintf(b, sizeof b, "%ld", v);
    return json_new(J_NUM, b);
}

static struct json *strs(const char *a, const char *b, const char *c, const char *d)
{
    const char *v[] = { a, b, c, d };
    struct json *arr = json_new(J_ARR, NULL);
    for (int i = 0; i < 4 && v[i]; i++)
        json_add(arr, NULL, str(v[i]));
    return arr;
}

static struct json *nums(const long *v, int n)
{
    struct json *arr = json_new(J_ARR, NULL);
    for (int i = 0; i < n; i++)
        json_add(arr, NULL, num(v[i]));
    return arr;
}

static struct json *need(const struct json *o, const char *key)
{
    struct json *v = json_get(o, key);
    if (!v)
        die("missing \"%s\" in tables", key);
    return v;
}

/* A shallow copy, so the same node can carry a different key. */
static struct json *dup_node(const struct json *v)
{
    struct json *c = json_new(v->type, v->str);
    c->item = v->item;
    c->n = v->n;
    return c;
}

static struct json *build_sizes(const struct json *tables)
{
    static const long overhang[] = { 200, 280, 500, 280 };
    const struct json *in = need(tables, "sizes");
    struct json *out = json_new(J_ARR, NULL);

    for (size_t i = 0; i < in->n; i++) {
        struct json *s = in->item[i];
        const char *key = s->key;
        if (!key)
            die("size entry missing key");
        char base[64], name[80], pwg[64] = "";
        size_t blen = strcspn(key, ".");
        if (blen >= sizeof base)
            die("size key too long: %s", key);
        memcpy(base, key, blen);
        base[blen] = '\0';
        size_t len = strlen(key);
        int borderless = len >= 10 && !strcmp(key + len - 10, ".FullBleed");
        if (borderless && !json_get(in, base))
            continue;

        double w = atof(need(s, "w")->str), h = atof(need(s, "h")->str);
        name[0] = '\0';
        for (size_t k = 0; k < sizeof PWG / sizeof *PWG; k++)
            if (!strcmp(PWG[k].key, base)) {
                snprintf(name, sizeof name, "%s", PWG[k].name);
                snprintf(pwg, sizeof pwg, "%s", PWG[k].pwg);
            }
        if (!name[0]) {
            size_t j = 0;
            for (const char *p = base; *p; p++)
                if (*p != '-')
                    name[j++] = (char)tolower((unsigned char)*p);
            name[j] = '\0';
            snprintf(pwg, sizeof pwg, "custom_canon_%ldx%ldmm",
                     lrint(w / 72 * 25.4), lrint(h / 72 * 25.4));
        }

        struct json *px;
        if (borderless) {
            long v[] = { lrint(w * RES / 72) + 132, lrint(h * RES / 72) + 165 };
            strcat(name, ".bl");
            px = nums(v, 2);
        } else {
            px = dup_node(need(s, "print"));
        }

        struct json *e = json_new(J_OBJ, NULL);
        json_add(e, "name", str(name));
        json_add(e, "text", dup_node(need(s, "label")));
        json_add(e, "w", dup_node(need(s, "w")));
        json_add(e, "h", dup_node(need(s, "h")));
        json_add(e, "ia", dup_node(need(s, "ia")));
        json_add(e, "print", px);
        json_add(e, "pwg", str(pwg));
        if (borderless)
            json_add(e, "overhang", nums(overhang, 4));
        json_add(out, NULL, e);
    }
    return out;
}

static struct json *build(const struct json *tables, const char *device_id)
{
    struct json *m = json_new(J_OBJ, NULL);
    json_add(m, "id", str("canong1010"));
    json_add(m, "model", str("G1010 series"));
    json_add(m, "nickname", str("Canon G1010 series"));
    json_add(m, "device_id", str(device_id));
    /* protocol 1 / datetime false: as in data/g1010-model.json and the docs */
    json_add(m, "protocol", num(1));
    json_add(m, "datetime", no());
    json_add(m, "mono_only", no());
    json_add(m, "default_gray", no());
    json_add(m, "color", yes());
    json_add(m, "duplex", no());
    json_add(m, "optimization", no());
    json_add(m, "resolution", num(RES));
    json_add(m, "default_size", str("A4"));
    json_add(m, "default_media", str("plain"));

    struct json *q = json_new(J_OBJ, NULL);
    json_add(q, "levels", strs("auto", "best", "normal", "fast_draft"));
    json_add(q, "draft_res", num(300));
    json_add(q, "draft_media", strs("stationery", NULL, NULL, NULL));
    json_add(m, "quality", q);

    json_add(m, "maint_style", str("ivec"));
    json_add(m, "maint_datetime", no());
    json_add(m, "maint_hostenv", no());

    struct json *maint = json_new(J_OBJ, NULL), *o;
    o = json_new(J_OBJ, NULL);
    json_add(o, "regular", strs("all", "group1", "group2", NULL));
    json_add(o, "deep", strs("all", "group1", "group2", NULL));
    json_add(o, "choke", strs("all", "group1", "group2", NULL));
    json_add(maint, "Cleaning", o);
    o = json_new(J_OBJ, NULL);
    json_add(o, "roller", json_new(J_ARR, NULL));
    json_add(o, "platen", json_new(J_ARR, NULL));
    json_add(maint, "RollerCleaning", o);
    o = json_new(J_OBJ, NULL);
    json_add(o, "nozzle_check", json_new(J_ARR, NULL));
    json_add(o, "half_auto_registration", json_new(J_ARR, NULL));
    json_add(o, "manual_registration", json_new(J_ARR, NULL));
    json_add(o, "regi_check", json_new(J_ARR, NULL));
    json_add(maint, "TestPrint", o);
    json_add(m, "maint", maint);

    json_add(m, "sizes", build_sizes(tables));

    struct json *media = json_new(J_ARR, NULL);
    for (size_t i = 0; i < sizeof MEDIA / sizeof *MEDIA; i++) {
        struct json *e = json_new(J_OBJ, NULL);
        json_add(e, "name", str(MEDIA[i][0]));
        json_add(e, "text", str(MEDIA[i][1]));
        json_add(e, "ivec", str(MEDIA[i][2]));
        json_add(media, NULL, e);
    }
    json_add(m, "media", media);
    return m;
}

static void save(const char *path, const struct json *v)
{
    FILE *f = fopen(path, "w");
    if (!f)
        die("cannot write %s", path);
    json_dump(f, v);
    if (fclose(f))
        die("%s: write failed", path);
}

static const char *model_name(const struct json *m)
{
    struct json *v = json_get(m, "model");
    if (!v || v->type != J_STR)
        die("a model entry has no \"model\" name");
    return v->str;
}

static int by_model(const void *a, const void *b)
{
    return strcmp(model_name(*(struct json *const *)a), model_name(*(struct json *const *)b));
}

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "make")) {
        struct json *m = build(json_load(argv[2]), argv[3]);
        save(argv[4], m);
        struct json *sizes = json_get(m, "sizes");
        printf("sizes: %zu   media: %zu\n", sizes->n, json_get(m, "media")->n);
        for (size_t i = 0; i < sizes->n; i++) {
            struct json *s = sizes->item[i], *px = json_get(s, "print");
            if (!px || px->type != J_ARR || px->n != 2)
                die("bad \"print\" entry");
            printf("  %-18s %-10s print=[%s, %s]\n", json_get(s, "name")->str,
                   json_get(s, "pwg")->str, px->item[0]->str, px->item[1]->str);
        }
    } else if (argc == 4 && !strcmp(argv[1], "add")) {
        struct json *d = json_load(argv[2]), *new = json_load(argv[3]);
        struct json *models = json_get(d, "models");
        if (!models || models->type != J_ARR)
            die("%s: no \"models\" array", argv[2]);
        size_t n = 0;
        for (size_t i = 0; i < models->n; i++)
            if (strcmp(model_name(models->item[i]), model_name(new)))
                models->item[n++] = models->item[i];
        models->n = n;
        json_add(models, NULL, new);
        qsort(models->item, models->n, sizeof *models->item, by_model);
        save(argv[2], d);
        int has_g1010 = 0;
        for (size_t i = 0; i < models->n; i++)
            if (!strcmp(model_name(models->item[i]), "G1010 series")) {
                has_g1010 = 1;
                break;
            }
        printf("models now: %zu\nG1010 present: %s\n", models->n,
               has_g1010 ? "True" : "False");
    } else {
        die("usage: profile-tool make TABLES.json DEVICE_ID OUT.json | add MODELS.json MODEL.json");
    }
    return 0;
}
