/* canon-maint - G1010 maintenance through a CUPS server (C port of the shell script).
 * CANON_SERVER, CANON_QUEUE and CANON_YES override the defaults. */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *server, *queue;

static const char *env_or(const char *name, const char *fallback)
{
    const char *v = getenv(name);
    return v && *v ? v : fallback;
}

static void usage(void)
{
    printf("canon-maint - Canon PIXMA G1010 maintenance via CUPS server %s\n\n"
        "  canon-maint status                 printer state and any error code\n"
        "  canon-maint nozzle                 nozzle check pattern\n"
        "  canon-maint clean        [group]   print head cleaning          (~15s)\n"
        "  canon-maint deep-clean   [group]   deep cleaning                (~3 min)\n"
        "  canon-maint flush        [group]   ink flush / system cleaning  (~9 min, lots of ink)\n"
        "  canon-maint align                  print head alignment\n"
        "  canon-maint roller                 paper feed roller cleaning\n"
        "  canon-maint platen                 bottom plate cleaning (fold a sheet first)\n"
        "  canon-maint list                   what the server says it supports\n\n"
        "  group: all (default) | black | color\n\n"
        "Warnings\n"
        "  flush  uses a large amount of ink; Canon warns it can damage the head if the\n"
        "         tanks are not full. Check the tanks first.\n"
        "  platen needs a sheet folded in half lengthwise and loaded, crease facing you.\n\n"
        "Examples\n"
        "  canon-maint nozzle\n"
        "  canon-maint deep-clean black\n"
        "  CANON_QUEUE=Other_Queue canon-maint clean\n", server);
}

/* Run a program without a shell. If out is non-NULL, capture stdout there. */
static pid_t spawn(char *const argv[], FILE **out, int merge_err)
{
    int fd[2];
    if (out && pipe(fd))
        return -1;
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        if (out) {
            dup2(fd[1], STDOUT_FILENO);
            if (merge_err)
                dup2(fd[1], STDERR_FILENO);
            else if (!freopen("/dev/null", "w", stderr))
                _exit(127);
            close(fd[0]);
            close(fd[1]);
        }
        execvp(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }
    if (out) {
        close(fd[1]);
        *out = fdopen(fd[0], "r");
    }
    return pid;
}

static int wait_for(pid_t pid)
{
    int st;
    if (pid < 0 || waitpid(pid, &st, 0) < 0)
        return 1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

static int send_cmd(const char *cmd, const char *desc)
{
    char path[512], title[128];
    int pn = snprintf(path, sizeof path, "%s/canon-maint.XXXXXX", env_or("TMPDIR", "/tmp"));
    if (pn < 0 || (size_t)pn >= sizeof path) {
        fputs("TMPDIR path too long\n", stderr);
        exit(1);
    }
    int fd = mkstemp(path);
    if (fd < 0) {
        fputs("mktemp failed\n", stderr);
        exit(1);
    }
    if (dprintf(fd, "#CUPS-COMMAND\n%s\n", cmd) < 0) {
        close(fd);
        unlink(path);
        fputs("failed to write temp command file\n", stderr);
        exit(1);
    }
    close(fd);

    printf("sending %s to %s\n", desc, queue);
    snprintf(title, sizeof title, "canon-maint: %s", desc);
    char *argv[] = { "lp", "-h", (char *)server, "-d", (char *)queue, "-t", title, path, NULL };
    int rc = wait_for(spawn(argv, NULL, 0));
    unlink(path);
    return rc;
}

static const char *ink_group(const char *g)
{
    if (!g || !*g || !strcmp(g, "all"))
        return "all";
    if (!strcmp(g, "black") || !strcmp(g, "k"))
        return "group1";
    if (!strcmp(g, "color") || !strcmp(g, "c") || !strcmp(g, "colour"))
        return "group2";
    fprintf(stderr, "unknown ink group '%s' (use: all, black, color)\n", g);
    exit(1);
}

static void status(void)
{
    char *argv[] = { "lpstat", "-h", (char *)server, "-p", (char *)queue, NULL };
    FILE *f = NULL;
    pid_t pid = spawn(argv, &f, 1);
    char line[1024];
    for (int n = 0; f && fgets(line, sizeof line, f); n++)
        if (n < 3)
            fputs(line, stdout);
    if (f)
        fclose(f);
    wait_for(pid);
}

static void list(void)
{
    static const char key[] = "printer-commands (1setOf keyword) = ";
    char uri[512], line[4096];
    snprintf(uri, sizeof uri, "ipp://%s/printers/%s", server, queue);
    char *argv[] = { "ipptool", "-tv", uri, "get-printer-attributes.test", NULL };

    printf("server advertises (printer-commands):\n  ");
    FILE *f = NULL;
    pid_t pid = spawn(argv, &f, 0);
    while (f && fgets(line, sizeof line, f)) {
        char *p = strstr(line, key);
        if (p)
            fputs(p + strlen(key), stdout);
    }
    if (f)
        fclose(f);
    wait_for(pid);

    puts("\nthis program also sends the extended IVEC commands, which the server accepts\n"
         "without advertising them:\n"
         "  com.canon.Cleaning    regular | deep | choke   [all|group1|group2]\n"
         "  com.canon.RollerCleaning  roller | platen\n"
         "  com.canon.TestPrint   nozzle_check | half_auto_registration | "
         "manual_registration | regi_check");
}

int main(int argc, char **argv)
{
    server = env_or("CANON_SERVER", "ranlabs-s1.n.b:631");
    queue = env_or("CANON_QUEUE", "Canon_G1010_series");

    if (argc < 2) {
        usage();
        return 2;
    }
    const char *a = argv[1], *group = argc > 2 ? argv[2] : NULL;
    char cmd[128];
    int rc = 0;

    if (!strcmp(a, "-h") || !strcmp(a, "--help") || !strcmp(a, "help")) {
        usage();
    } else if (!strcmp(a, "status")) {
        status();
    } else if (!strcmp(a, "list")) {
        list();
    } else if (!strcmp(a, "nozzle")) {
        rc = send_cmd("PrintSelfTestPage", "nozzle check");
    } else if (!strcmp(a, "align")) {
        rc = send_cmd("PrintAlignmentPage", "print head alignment");
    } else if (!strcmp(a, "roller")) {
        rc = send_cmd("com.canon.RollerCleaning roller", "roller cleaning");
    } else if (!strcmp(a, "platen")) {
        rc = send_cmd("com.canon.RollerCleaning platen", "bottom plate cleaning");
    } else if (!strcmp(a, "clean")) {
        snprintf(cmd, sizeof cmd, "com.canon.Cleaning regular %s", ink_group(group));
        rc = send_cmd(cmd, "cleaning");
    } else if (!strcmp(a, "deep-clean")) {
        snprintf(cmd, sizeof cmd, "com.canon.Cleaning deep %s", ink_group(group));
        rc = send_cmd(cmd, "deep cleaning");
    } else if (!strcmp(a, "flush")) {
        if (strcmp(env_or("CANON_YES", ""), "1")) {
            fputs("Ink flush (system cleaning) consumes a large amount of ink. Canon's manual warns\n"
                  "it can cause a failure if the ink tanks are not full. Check the tanks first.\n\n"
                  "Re-run with:  CANON_YES=1 canon-maint flush\n", stderr);
            return 1;
        }
        snprintf(cmd, sizeof cmd, "com.canon.Cleaning choke %s", ink_group(group));
        rc = send_cmd(cmd, "ink flush");
    } else {
        fprintf(stderr, "unknown command '%s' (try: canon-maint help)\n", a);
        return 1;
    }

    if (rc) {
        fprintf(stderr, "lp failed (rc=%d). Is %s reachable? Check: canon-maint status\n",
                rc, server);
        return 1;
    }
    return 0;
}
