/*
 * g1010 - Canon PIXMA G1010 maintenance driver (IVEC), C port of tools/g1010.py.
 * jobID 00000002 is accepted; 00000001 is silently ignored.
 */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_DEV "/dev/usb/lp0"
#define JID "00000002"
#define X1 "<?xml version=\"1.0\" encoding=\"utf-8\" ?>"   /* space before ?> */
#define X2 "<?xml version=\"1.0\" encoding=\"utf-8\"?>"    /* no space */
#define IV "xmlns:ivec=\"http://www.canon.com/ns/cmd/2008/07/common/\""
#define CL "</ivec:param_set></ivec:contents></cmd>"
#define DOC_MAX 65536

static const char *USAGE =
    "Usage:\n"
    "  g1010 status\n"
    "  g1010 nozzle | clean | deep-clean | flush\n"
    "  g1010 clean black|color      deep-clean black|color      flush black|color\n"
    "  g1010 roller | platen | align | reset-ink-counter\n"
    "\n"
    "  flush needs --yes.  Set G1010_DEV to use a device other than " DEFAULT_DEV ".\n";

struct status {
    char resp[64], status[64], detail[128], code[64];
};

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void sleep_ms(long ms)
{
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    while (nanosleep(&t, &t) == -1 && errno == EINTR)
        ;
}

/* StartJob + operation + EndJob. Parameters go before <ivec:jobID>. */
static int build_payload(char *out, size_t cap, const char *op, const char *params)
{
    int n = snprintf(out, cap,
        X1 "<cmd " IV "><ivec:contents><ivec:operation>StartJob</ivec:operation>"
        "<ivec:param_set servicetype=\"maintenance\"><ivec:jobID>" JID "</ivec:jobID>"
        "<ivec:bidi>0</ivec:bidi>" CL
        X2 "<cmd " IV "><ivec:contents><ivec:operation>%s</ivec:operation>"
        "<ivec:param_set servicetype=\"maintenance\">%s"
        "<ivec:jobID>" JID "</ivec:jobID>" CL
        X1 "<cmd " IV "><ivec:contents><ivec:operation>EndJob</ivec:operation>"
        "<ivec:param_set servicetype=\"maintenance\"><ivec:jobID>" JID "</ivec:jobID>" CL,
        op, params);
    return (n < 0 || (size_t)n >= cap) ? -1 : n;
}

/* Read one status document; returns its length (buf is NUL-terminated). */
static size_t read_doc(int fd, char *buf, size_t cap, double timeout)
{
    size_t len = 0;
    double end = now() + timeout;
    int idle = 0;

    buf[0] = '\0';
    while (now() < end && len < cap - 1) {
        struct pollfd p = { fd, POLLIN, 0 };
        if (poll(&p, 1, 250) <= 0) {
            if (len && ++idle >= 3)
                break;
            continue;
        }
        idle = 0;
        ssize_t d = read(fd, buf + len, cap - 1 - len);
        if (d < 0 && (errno == EAGAIN || errno == EINTR))
            continue;
        if (d <= 0)
            break;
        len += (size_t)d;
        buf[len] = '\0';
        if (strstr(buf, "</cmd>"))
            break;
    }
    return len;
}

static int write_all(int fd, const char *data, size_t len)
{
    size_t n = 0;
    double end = now() + 30.0;

    while (n < len) {
        ssize_t w = write(fd, data + n, len - n);
        if (w >= 0) {
            n += (size_t)w;
        } else if (errno == EAGAIN || errno == EINTR) {
            struct pollfd p = { fd, POLLOUT, 0 };
            poll(&p, 1, 50);
        } else {
            return -1;
        }
        if (now() > end) {
            errno = ETIMEDOUT;
            return -1;
        }
    }
    return 0;
}

/* Copy the trimmed text of the first <ivec:key>...</ivec:key>, or "". */
static void tag(const char *doc, const char *key, char *out, size_t cap)
{
    char open[64], close[64];
    out[0] = '\0';
    snprintf(open, sizeof open, "<ivec:%s>", key);
    snprintf(close, sizeof close, "</ivec:%s>", key);

    const char *a = strstr(doc, open);
    if (!a)
        return;
    a += strlen(open);
    const char *b = strstr(a, close);
    if (!b)
        return;
    while (a < b && strchr(" \t\r\n", *a))
        a++;
    while (b > a && strchr(" \t\r\n", b[-1]))
        b--;
    size_t n = (size_t)(b - a);
    if (n >= cap)
        n = cap - 1;
    memcpy(out, a, n);
    out[n] = '\0';
}

static int open_dev(void)
{
    const char *dev = getenv("G1010_DEV");
    if (!dev || !*dev)
        dev = DEFAULT_DEV;
    int fd = open(dev, O_RDWR | O_NONBLOCK | O_NOCTTY);
    if (fd < 0) {
        fprintf(stderr, "cannot open %s: %s\n", dev, strerror(errno));
        exit(1);
    }
    return fd;
}

static struct status get_status(void)
{
    static char doc[DOC_MAX];
    struct status s;
    int fd = open_dev();
    read_doc(fd, doc, sizeof doc, 2.5);
    close(fd);
    tag(doc, "response", s.resp, sizeof s.resp);
    tag(doc, "status", s.status, sizeof s.status);
    tag(doc, "status_detail", s.detail, sizeof s.detail);
    tag(doc, "current_support_code", s.code, sizeof s.code);
    return s;
}

static const char *or_dash(const char *s)
{
    return *s ? s : "-";
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);

    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) {
        fputs(USAGE, stdout);
        return 0;
    }
    const char *cmd = argv[1];

    if (!strcmp(cmd, "status")) {
        struct status s = get_status();
        printf("status=%s detail=%s code=%s resp=%s\n",
               s.status, or_dash(s.detail), or_dash(s.code), s.resp);
        return 0;
    }

    /* Parse the remaining arguments. A mistyped ink group is an error. */
    int takes_group = !strcmp(cmd, "clean") || !strcmp(cmd, "deep-clean") || !strcmp(cmd, "flush");
    int is_flush = !strcmp(cmd, "flush");
    const char *group = "all";
    int yes = 0;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--yes") && is_flush)
            yes = 1;
        else if (!strcmp(argv[i], "all") && takes_group)
            group = "all";
        else if (!strcmp(argv[i], "black") && takes_group)
            group = "group1";
        else if (!strcmp(argv[i], "color") && takes_group)
            group = "group2";
        else {
            fprintf(stderr, "unknown argument '%s'%s\n", argv[i],
                    takes_group ? " (ink group: all, black, color)" : "");
            return 1;
        }
    }

    const char *op, *type, *type_group = NULL;
    char label[64];

    if (!strcmp(cmd, "nozzle")) {
        op = "TestPrint"; type = "nozzle_check";
        snprintf(label, sizeof label, "nozzle check");
    } else if (!strcmp(cmd, "clean") || !strcmp(cmd, "deep-clean") || !strcmp(cmd, "flush")) {
        op = "Cleaning";
        type = !strcmp(cmd, "clean") ? "regular" : !strcmp(cmd, "deep-clean") ? "deep" : "choke";
        type_group = group;
        snprintf(label, sizeof label, "%s (%s, %s)", cmd, type, group);
    } else if (!strcmp(cmd, "roller") || !strcmp(cmd, "platen")) {
        op = "RollerCleaning"; type = cmd;
        snprintf(label, sizeof label, "%s cleaning", cmd);
    } else if (!strcmp(cmd, "align")) {
        op = "TestPrint"; type = "half_auto_registration";
        snprintf(label, sizeof label, "head alignment");
    } else if (!strcmp(cmd, "reset-ink-counter")) {
        op = "Cleaning"; type = "inkcounterreset"; type_group = "all";
        snprintf(label, sizeof label, "ink counter reset");
    } else {
        fputs(USAGE, stderr);
        return 1;
    }

    char params[256], payload[2048];
    if (type_group)
        snprintf(params, sizeof params,
                 "<ivec:inkgroup>%s</ivec:inkgroup><ivec:type>%s</ivec:type>", type_group, type);
    else
        snprintf(params, sizeof params, "<ivec:type>%s</ivec:type>", type);

    int len = build_payload(payload, sizeof payload, op, params);
    if (len < 0) {
        fputs("internal error: payload too large\n", stderr);
        return 1;
    }

    struct status s = get_status();
    if (strcmp(s.status, "idle")) {
        fprintf(stderr, "refusing: printer is '%s' (detail=%s, code=%s). Fix that first.\n",
                s.status, or_dash(s.detail), or_dash(s.code));
        return 1;
    }
    if (!strcmp(cmd, "flush") && !yes) {
        fputs("'flush' = System Cleaning. Canon warns this consumes a LOT of ink\n"
              "and can damage the head if the tanks are low. Re-run with --yes.\n", stderr);
        return 1;
    }

    static char drain[DOC_MAX];
    int fd = open_dev();
    read_doc(fd, drain, sizeof drain, 1.0);          /* drain stale status */
    if (write_all(fd, payload, (size_t)len)) {
        fprintf(stderr, "write failed: %s\n", strerror(errno));
        close(fd);
        return 1;
    }
    printf("sent %d bytes -> %s\n", len, label);
    sleep_ms(400);
    read_doc(fd, drain, sizeof drain, 2.0);
    close(fd);

    char last[300] = "";
    for (int i = 0; i < 600; i++) {                  /* system cleaning is slow */
        sleep_ms(3000);
        s = get_status();
        char cur[300];
        snprintf(cur, sizeof cur, "status=%s detail=%s code=%s",
                 s.status, or_dash(s.detail), or_dash(s.code));
        if (strcmp(cur, last)) {
            printf("  %s\n", cur);
            strcpy(last, cur);
        }
        if (!strcmp(s.status, "idle")) {
            puts("done.");
            return 0;
        }
        if (!strcmp(s.status, "stopped")) {
            fprintf(stderr, "printer STOPPED: support code %s (detail=%s)\n",
                    *s.code ? s.code : "?", *s.detail ? s.detail : "?");
            return 2;
        }
    }
    fputs("gave up waiting\n", stderr);
    return 3;
}
