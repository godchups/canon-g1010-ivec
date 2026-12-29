/*
 * ppd-tool - PPD helpers for the G1010.
 *   ppd-tool augment QUEUE.ppd              add the IVEC maintenance filter
 *   ppd-tool quality QUEUE.ppd              add the cupsPrintQuality ladder
 *   ppd-tool margins QUEUE.ppd TABLES.json  set real printable areas
 *   ppd-tool mac-labels [QUEUE]             label options for the macOS dialog
 */
#define _DEFAULT_SOURCE
#include "json.h"
#include "util.h"
#include <math.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int starts(const char *s, const char *prefix)
{
    return !strncmp(s, prefix, strlen(prefix));
}

static void augment(const char *ppd)
{
    static const char *block[] = {
        "",
        "*% ---- canon-ivec IVEC maintenance (added; G1010 speaks IVEC for control) ----",
        "*cupsFilter: \"application/vnd.cups-command 0 cmdtocanonivec\"",
        "*cupsCommands: \"Clean PrintSelfTestPage PrintAlignmentPage\"",
        "*cnivecProtocol: \"1\"",
        "*cnivecMaintStyle: \"ivec\"",
        "*cnivecMaintDateTime: \"False\"",
        "*cnivecMaintHostEnv: \"False\"",
        "*cnivecMaint Cleaning.regular: \"all,group1,group2\"",
        "*cnivecMaint Cleaning.deep: \"all,group1,group2\"",
        "*cnivecMaint Cleaning.choke: \"all,group1,group2\"",
        "*cnivecMaint RollerCleaning.roller: \"\"",
        "*cnivecMaint RollerCleaning.platen: \"\"",
        "*cnivecMaint TestPrint.nozzle_check: \"\"",
        "*cnivecMaint TestPrint.half_auto_registration: \"\"",
        "*cnivecMaint TestPrint.manual_registration: \"\"",
        "*cnivecMaint TestPrint.regi_check: \"\"",
    };
    struct lines in = split_lines(read_text(ppd)), out = { 0 };

    for (size_t i = 0; i < in.n; i++) {
        const char *l = in.v[i];
        if (starts(l, "*cupsCommands:"))
            continue;
        if (starts(l, "*cupsFilter:")) {
            const char *p = l + strlen("*cupsFilter:");
            p += strspn(p, " \t");
            if (starts(p, "\"application/vnd.cups-command"))
                continue;
        }
        lines_insert(&out, out.n, l);
    }
    for (size_t i = out.n; i-- > 0;) {
        if (!starts(out.v[i], "*cupsFilter:"))
            continue;
        for (size_t k = 0; k < sizeof block / sizeof *block; k++)
            lines_insert(&out, i + 1 + k, block[k]);
        backup(ppd, ".orig-gutenprint");
        write_lines(ppd, &out);
        printf("augmented %s\n", ppd);
        return;
    }
    die("no *cupsFilter line found");
}

static void quality(const char *ppd)
{
    static const char *block[] = {
        "*% ---- explicit print quality ladder (CUPS had none; print-quality=5 was a no-op) ----",
        "*OpenUI *cupsPrintQuality/Print Quality: PickOne",
        "*OrderDependency: 100 AnySetup *cupsPrintQuality",
        "*DefaultcupsPrintQuality: Normal",
        "*cupsPrintQuality Draft/Draft (300x300, fastest): \"<</HWResolution[300 300]/cupsCompression 3>>setpagedevice\"",
        "*cupsPrintQuality Normal/Normal (600x600): \"<</HWResolution[600 600]/cupsCompression 2>>setpagedevice\"",
        "*cupsPrintQuality High/High (600x600 HIGH): \"<</HWResolution[600 600]/cupsCompression 1>>setpagedevice\"",
        "*CloseUI *cupsPrintQuality",
    };
    struct lines l = split_lines(read_text(ppd));

    for (size_t i = 0; i < l.n; i++)
        if (starts(l.v[i], "*OpenUI *cupsPrintQuality"))
            die("already present");
    for (size_t i = l.n; i-- > 0;) {
        if (!starts(l.v[i], "*OpenUI *PageSize"))
            continue;
        for (size_t k = 0; k < sizeof block / sizeof *block; k++)
            lines_insert(&l, i + k, block[k]);
        write_lines(ppd, &l);
        puts("cupsPrintQuality added");
        return;
    }
    die("no *OpenUI *PageSize line found; nothing changed");
}

struct page { char key[64]; double w, h; };
struct area { long w, h; double v[4]; };

static void copy_group(char *dst, size_t cap, const char *s, regmatch_t m)
{
    int n = snprintf(dst, cap, "%.*s", (int)(m.rm_eo - m.rm_so), s + m.rm_so);
    if (n < 0 || (size_t)n >= cap)
        die("PPD field too long");
}

static double group_num(const char *s, regmatch_t m)
{
    char t[64];
    copy_group(t, sizeof t, s, m);
    return atof(t);
}

static void margins(const char *ppd, const char *tables_path)
{
    struct json *sizes = json_get(json_load(tables_path), "sizes");
    if (!sizes || sizes->type != J_OBJ)
        die("%s: no \"sizes\" object", tables_path);

    struct area *canon = xrealloc(NULL, sizes->n * sizeof *canon);
    size_t ncanon = 0;
    for (size_t i = 0; i < sizes->n; i++) {
        struct json *s = sizes->item[i];
        struct json *ia = json_get(s, "ia"), *key = json_get(s, "key");
        struct json *w = json_get(s, "w"), *h = json_get(s, "h");
        if (!ia || ia->type != J_ARR || ia->n != 4 ||
            !key || key->type != J_STR ||
            !w || w->type != J_NUM || !h || h->type != J_NUM)
            continue;
        size_t len = strlen(key->str);
        if (len >= 10 && !strcmp(key->str + len - 10, ".FullBleed"))
            continue;
        struct area *a = &canon[ncanon++];
        a->w = lrint(atof(w->str));
        a->h = lrint(atof(h->str));
        for (int k = 0; k < 4; k++)
            a->v[k] = atof(ia->item[k]->str);
    }

    struct lines l = split_lines(read_text(ppd));
    regex_t page_re, area_re;
    if (regcomp(&page_re, "^\\*PageSize ([^/[:space:]]+)/[^:]*:[[:space:]]*"
                          "\"<</PageSize\\[([0-9.]+) ([0-9.]+)\\]", REG_EXTENDED) ||
        regcomp(&area_re, "^\\*ImageableArea ([^/[:space:]]+)/([^:]*):[[:space:]]*"
                          "\"([0-9.]+) ([0-9.]+) ([0-9.]+) ([0-9.]+)\"", REG_EXTENDED))
        die("internal regex error");

    struct page *pages = xrealloc(NULL, l.n * sizeof *pages);
    size_t npages = 0;
    regmatch_t m[7];
    for (size_t i = 0; i < l.n; i++) {
        if (regexec(&page_re, l.v[i], 4, m, 0))
            continue;
        struct page *p = &pages[npages++];
        copy_group(p->key, sizeof p->key, l.v[i], m[1]);
        p->w = group_num(l.v[i], m[2]);
        p->h = group_num(l.v[i], m[3]);
    }

    struct lines report = { 0 };
    size_t kept = 0, skipped = 0;
    for (size_t i = 0; i < l.n; i++) {
        const char *s = l.v[i];
        if (regexec(&area_re, s, 7, m, 0))
            continue;
        char key[64], label[256];
        copy_group(key, sizeof key, s, m[1]);
        copy_group(label, sizeof label, s, m[2]);
        double left = group_num(s, m[3]), bot = group_num(s, m[4]);
        double right = group_num(s, m[5]), top = group_num(s, m[6]);

        const struct page *p = NULL;
        for (size_t k = npages; k-- > 0 && !p;)
            if (!strcmp(pages[k].key, key))
                p = &pages[k];
        if (!p || starts(key, "CD")) {      /* printable discs: margins N/A */
            skipped++;
            continue;
        }
        if (!(left < 1 && bot < 1 && right > p->w - 1 && top > p->h - 1)) {
            kept++;                         /* already has real margins */
            continue;
        }
        long w = lrint(p->w), h = lrint(p->h);
        double v[4] = { left + 9.64, bot + 14.17, right - 9.64, top - 8.50 };
        const char *tag = "default";
        for (size_t k = ncanon; k-- > 0;)
            if (canon[k].w == w && canon[k].h == h) {
                memcpy(v, canon[k].v, sizeof v);
                tag = "canon";
                break;
            }

        char line[1024], note[256];
        snprintf(note, sizeof note, "  %-16s %ldx%ld  -> %.2f %.2f %.2f %.2f  [%s]",
                 key, w, h, v[0], v[1], v[2], v[3], tag);
        lines_insert(&report, report.n, note);
        int ln = snprintf(line, sizeof line, "*ImageableArea %s/%s:\"%.2f %.2f %.2f %.2f\"%s",
                          key, label, v[0], v[1], v[2], v[3], s + m[0].rm_eo);
        if (ln < 0 || (size_t)ln >= sizeof line)
            die("PPD line too long");
        l.v[i] = xstrdup(line);
    }

    backup(ppd, ".orig-v2");
    write_lines(ppd, &l);
    printf("updated %zu, already had margins %zu, skipped %zu\n", report.n, kept, skipped);
    for (size_t i = 0; i < report.n; i++)
        puts(report.v[i]);
}

static void mac_labels(const char *queue)
{
    static const struct { const char *from, *to; } rep[] = {
        { "*OpenUI *PageSize:", "*OpenUI *PageSize/Media Size:" },
        { "*OpenUI *PageRegion:", "*OpenUI *PageRegion/Media Size:" },
        { "*OpenUI *MediaType:", "*OpenUI *MediaType/Media Type:" },
        { "*OpenUI *ColorModel:", "*OpenUI *ColorModel/Color Mode:" },
        { "*OpenUI *cupsPrintQuality:", "*OpenUI *cupsPrintQuality/Quality:" },
    };
    char path[1024];
    if (strchr(queue, '/'))
        die("queue name must not contain '/'");
    snprintf(path, sizeof path, "/private/etc/cups/ppd/%s.ppd", queue);
    if (access(path, F_OK))
        die("No PPD for queue '%s' (%s)", queue, path);
    if (geteuid())
        die("Run with sudo.");

    backup(path, ".orig-labels");
    struct lines l = split_lines(read_text(path));
    for (size_t i = 0; i < l.n; i++)
        for (size_t k = 0; k < sizeof rep / sizeof *rep; k++)
            if (starts(l.v[i], rep[k].from)) {
                char line[1024];
                int ln = snprintf(line, sizeof line, "%s%s", rep[k].to, l.v[i] + strlen(rep[k].from));
                if (ln < 0 || (size_t)ln >= sizeof line)
                    die("PPD line too long");
                l.v[i] = xstrdup(line);
                break;
            }
    write_lines(path, &l);

    /* fixed command string; no user input reaches the shell */
    if (system("launchctl kickstart -k system/org.cups.cupsd 2>/dev/null || killall cupsd"))
        fputs("could not restart cupsd; restart it manually\n", stderr);
    sleep(2);

    printf("Labelled panes in %s:\n", path);
    for (size_t i = 0; i < l.n; i++)
        if (starts(l.v[i], "*OpenUI"))
            printf("  %s\n", l.v[i]);
    puts("\nPrint Quality choices:");
    for (size_t i = 0; i < l.n; i++)
        if (starts(l.v[i], "*cupsPrintQuality ")) {
            char *end = strstr(l.v[i], " setpagedevice");
            printf("  %.*s\n", (int)(end ? end - l.v[i] : (long)strlen(l.v[i])), l.v[i]);
        }
    puts("\nReopen the print dialog (and use Show Details) to see Quality.");
}

int main(int argc, char **argv)
{
    const char *c = argc > 1 ? argv[1] : "";
    if (!strcmp(c, "augment") && argc == 3)
        augment(argv[2]);
    else if (!strcmp(c, "quality") && argc == 3)
        quality(argv[2]);
    else if (!strcmp(c, "margins") && argc == 4)
        margins(argv[2], argv[3]);
    else if (!strcmp(c, "mac-labels") && argc <= 3)
        mac_labels(argc == 3 ? argv[2] : "Canon_G1010");
    else
        die("usage: ppd-tool augment PPD | quality PPD | margins PPD TABLES.json | mac-labels [QUEUE]");
    return 0;
}
