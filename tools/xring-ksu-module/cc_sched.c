// SPDX-License-Identifier: GPL-3.0-or-later
// Unprivileged bounded Android probe. Columns: monotonic us, then
// SpringBoard and backboardd main thread run ns, ready ns, slices.
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef unsigned long long U;
static U clock_us(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return (U)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static int thread_fd(const char *arg, const char *name) {
    char path[80], buf[32] = {0};
    if (!*arg || strlen(arg) > 9 || strspn(arg, "0123456789") != strlen(arg)) return -1;
    snprintf(path, sizeof path, "/proc/%s", arg);
    int dir = open(path, O_DIRECTORY | O_RDONLY);
    if (dir < 0) return -1;
    int fd = openat(dir, "comm", O_RDONLY);
    if (fd < 0 || read(fd, buf, sizeof buf - 1) <= 0 || strcmp(buf, name)) return -1;
    close(fd);
    fd = openat(dir, "schedstat", O_RDONLY);
    close(dir);
    return fd;
}

static int read_stats(int fd, U *p) {
    char buf[128] = {0};
    return pread(fd, buf, sizeof buf - 1, 0) > 0 &&
           sscanf(buf, "%llu %llu %llu", p, p+1, p+2) == 3;
}

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    int home = thread_fd(argv[1], "SpringBoard\n");
    int back = thread_fd(argv[2], "backboardd\n");
    if (home < 0 || back < 0) return 2;
    U start = clock_us(), v[6];
    if (!start) return 3;
    for (unsigned i = 0; i < 750; ++i) {
        U now = clock_us();
        if (!now || now < start || now - start >= 15000000) break;
        if (!read_stats(home, v) || !read_stats(back, v+3)) return 4;
        U end = clock_us();
        if (end < now) return 5;
        printf("%llu %llu %llu %llu %llu %llu %llu %llu\n",
               now, v[0], v[1], v[2], v[3], v[4], v[5], end-now);
        usleep(20000);
    }
    return fflush(stdout) != 0;
}
