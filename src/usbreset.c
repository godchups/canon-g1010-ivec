/* usbreset - release usblp, USBDEVFS_RESET, re-bind. Linux only; run as root. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/usbdevice_fs.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int read_file(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    size_t n = fread(buf, 1, cap - 1, f);
    buf[n] = '\0';
    fclose(f);
    return 0;
}

/* Find the Canon printer interface, e.g. "1-2:1.0". */
static int find_iface(char *out, size_t cap)
{
    glob_t g;
    int found = -1;
    if (glob("/sys/bus/usb/devices/*:*/ieee1284_id", 0, NULL, &g))
        return -1;
    for (size_t i = 0; i < g.gl_pathc && found; i++) {
        char id[1024];
        if (read_file(g.gl_pathv[i], id, sizeof id) || !strstr(id, "Canon"))
            continue;
        char *end = strrchr(g.gl_pathv[i], '/');
        *end = '\0';
        char *name = strrchr(g.gl_pathv[i], '/') + 1;
        snprintf(out, cap, "%s", name);
        found = 0;
    }
    globfree(&g);
    return found;
}

static int sysfs_int(const char *base, const char *attr, int *value)
{
    char path[256], buf[32];
    snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/%s", base, attr);
    if (read_file(path, buf, sizeof buf))
        return -1;
    return sscanf(buf, "%d", value) == 1 ? 0 : -1;
}

static void driver_write(const char *action, const char *iface, const char *ok_msg)
{
    char path[128];
    snprintf(path, sizeof path, "/sys/bus/usb/drivers/usblp/%s", action);
    int fd = open(path, O_WRONLY);
    if (fd < 0 || write(fd, iface, strlen(iface)) < 0)
        printf("%s: %s\n", action, strerror(errno));
    else
        puts(ok_msg);
    if (fd >= 0)
        close(fd);
}

int main(void)
{
    char iface[64], base[64], node[64];
    int bus, num, ok = 0;

    setvbuf(stdout, NULL, _IOLBF, 0);
    if (find_iface(iface, sizeof iface)) {
        puts("printer interface not found");
        return 1;
    }
    snprintf(base, sizeof base, "%.*s", (int)strcspn(iface, ":"), iface);
    if (sysfs_int(base, "busnum", &bus) || sysfs_int(base, "devnum", &num)) {
        puts("cannot read bus/device number");
        return 1;
    }
    snprintf(node, sizeof node, "/dev/bus/usb/%03d/%03d", bus, num);
    printf("interface=%s base=%s node=%s\n", iface, base, node);

    driver_write("unbind", iface, "unbound usblp");
    usleep(500000);

    int fd = open(node, O_RDWR);
    if (fd >= 0 && ioctl(fd, USBDEVFS_RESET, 0) >= 0) {
        puts("USBDEVFS_RESET ok");
        ok = 1;
    } else {
        printf("reset ioctl: %s\n", strerror(errno));
    }
    if (fd >= 0)
        close(fd);

    sleep(2);
    driver_write("bind", iface, "re-bound usblp");
    sleep(1);

    glob_t g;
    printf("lp devices:");
    if (!glob("/dev/usb/lp*", 0, NULL, &g)) {
        for (size_t i = 0; i < g.gl_pathc; i++)
            printf(" %s", g.gl_pathv[i]);
        globfree(&g);
    }
    putchar('\n');
    return ok ? 0 : 1;
}
