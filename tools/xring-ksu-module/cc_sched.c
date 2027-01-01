// SPDX-License-Identifier: GPL-3.0-or-later
// By default unprivileged. Optional privileged IO counters only. Bounded Android probe. Columns: monotonic us, then
// SpringBoard and backboardd main thread run ns, ready ns, slices.
// Then read time (us), last CPU, allowed mask, sampled policy kHz.
// CPU and frequency are snapshots, not time-weighted residency.
#include <fcntl.h>
#include <stdlib.h>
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

static int thread_fd(const char *arg, const char *name, const char *file) {
    char path[80], buf[32] = {0};
    if (!*arg || strlen(arg) > 9 || strspn(arg, "0123456789") != strlen(arg)) return -1;
    snprintf(path, sizeof path, "/proc/%s/task/%s", arg, arg);
    int dir = open(path, O_DIRECTORY | O_RDONLY);
    if (dir < 0) return -1;
    int fd = openat(dir, "comm", O_RDONLY);
    if (fd < 0 || read(fd, buf, sizeof buf - 1) <= 0 || strcmp(buf, name)) return -1;
    close(fd);
    fd = openat(dir, file, O_RDONLY);
    close(dir);
    return fd;
}

static int read_stats(int fd, U *p) {
    char buf[128] = {0};
    return pread(fd, buf, sizeof buf - 1, 0) > 0 &&
           sscanf(buf, "%llu %llu %llu", p, p+1, p+2) == 3;
}

// SpringBoard leader only. Minor, major, delayacct_blkio_ticks and
// instantaneous state (1 running/runnable, 2 interruptible, 3 D, 0 other).
// A zero delay delta may also mean the kernel does not account it.
// VmSwap is process-wide KiB. The three vmstat counters are system-wide.
static int vm_counts(int fd, U *out) {
    char buf[8192] = {0};
    if (pread(fd, buf, sizeof buf - 1, 0) <= 0) return 0;
    const char *keys[] = {"\npswpin ", "\nworkingset_refault_anon ", "\nworkingset_refault_file "};
    for (unsigned i=0; i<3; i++) {
        const char *p = strstr(buf, keys[i]);
        if (!p || sscanf(p+strlen(keys[i]), "%llu", out+i) != 1) return 0;
    }
    return 1;
}

struct Faults { U minor, major, ticks, swap; unsigned state; };

static int placement(int stat, int status, int *freq, unsigned *cpu, unsigned *mask, unsigned *khz, struct Faults *faults) {
    char line[4096] = {0}, buf[32] = {0};
    if (pread(stat, line, sizeof line - 1, 0) <= 0) return 0;
    char *end = strrchr(line, ')');
    if (!end) return 0;
    char *save, *field = strtok_r(end + 1, " ", &save);
    for (int n = 3; n <= 42; ++n, field = strtok_r(NULL, " ", &save)) {
        if (!field) return 0;
        if (n == 3) faults->state = *field == 'R' ? 1 : *field == 'S' ? 2 : *field == 'D' ? 3 : 0;
        if (n == 10 && sscanf(field, "%llu", &faults->minor) != 1) return 0;
        if (n == 12 && sscanf(field, "%llu", &faults->major) != 1) return 0;
        if (n == 39 && (sscanf(field, "%u", cpu) != 1 || *cpu >= 10)) return 0;
        if (n == 42 && sscanf(field, "%llu", &faults->ticks) != 1) return 0;
    }
    ssize_t len = pread(status, line, sizeof line - 1, 0);
    if (len <= 0) return 0;
    line[len] = 0;
    char *allowed = strstr(line, "\nCpus_allowed:");
    if (!allowed || sscanf(allowed, " Cpus_allowed: %x", mask) != 1 || !*mask || *mask > 1023) return 0;
    char *swap = strstr(line, "\nVmSwap:");
    if (!swap || sscanf(swap, " VmSwap: %llu", &faults->swap) != 1) return 0;
    int fd = freq[*cpu / 4];
    if (fd < 0 || pread(fd, buf, sizeof buf - 1, 0) <= 0 || sscanf(buf, "%u", khz) != 1) *khz = 0;
    return 1;
}

int main(int argc, char **argv) {
    int io = argc == 4 && !strcmp(argv[3], "--io");
    if (argc != 3 && !io) return 1;
    int home = thread_fd(argv[1], "SpringBoard\n", "schedstat");
    int stat = thread_fd(argv[1], "SpringBoard\n", "stat");
    int status = thread_fd(argv[1], "SpringBoard\n", "status");
    int vm = open("/proc/vmstat", O_RDONLY);
    U counts[3];
    int track = vm_counts(vm, counts);
    int freq[3];
    for (int j=0; j<3; ++j) {
        char path[100];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpufreq/policy%d/scaling_cur_freq", 4*j);
        freq[j] = open(path, O_RDONLY);
    }
    int back = thread_fd(argv[2], "backboardd\n", "schedstat");
    if (home < 0 || back < 0) return 2;
    int leader = -1, group = -1, waitfd = -1;
    U reads[2];
    if (io) {
        if (!track) return 8;
        leader = thread_fd(argv[1], "SpringBoard\n", "io");
        char path[64];
        snprintf(path, sizeof path, "/proc/%s/io", argv[1]);
        group = open(path, O_RDONLY);
        waitfd = thread_fd(argv[1], "SpringBoard\n", "wchan");
        if (leader < 0 || group < 0) return 8;
    }
    U start = clock_us(), v[6];
    if (!start) return 3;
    for (unsigned i = 0; i < 750; ++i) {
        U now = clock_us();
        if (!now || now < start || now - start >= 15000000) break;
        if (!read_stats(home, v) || !read_stats(back, v+3)) return 4;
        unsigned cpu = 0, mask, khz;
        struct Faults faults = {0};
        if (!placement(stat, status, freq, &cpu, &mask, &khz, &faults)) return 6;
        if (track && !vm_counts(vm, counts)) return 7;
        if (io) for (int j=0; j<2; ++j) {
            char buf[512] = {0};
            if (pread(j ? group : leader, buf, sizeof buf - 1, 0) <= 0) return 9;
            const char *key = strstr(buf, "\nread_bytes:");
            if (!key || sscanf(key, " read_bytes: %llu", reads+j) != 1) return 9;
        }
        // Sample is separate from stat. Never emit a symbol or address.
        unsigned wait = 0;
        if (io && waitfd >= 0) {
            char buf[128] = {0};
            if (pread(waitfd, buf, sizeof buf - 1, 0) > 0 && buf[0] != '0') {
                if (strstr(buf, "futex")) wait = 1;
                else if (strstr(buf, "poll") || strstr(buf, "ep_")) wait = 2;
                else if (strstr(buf, "sleep")) wait = 3;
                else if (strstr(buf, "page") || strstr(buf, "folio")) wait = 4;
                else wait = 5;
            }
        }
        U end = clock_us();
        if (end < now) return 5;
        printf("%llu %llu %llu %llu %llu %llu %llu %llu %u %u %u %llu %llu %llu %u",
               now, v[0], v[1], v[2], v[3], v[4], v[5], end-now, cpu, mask, khz,
               faults.minor, faults.major, faults.ticks, faults.state);
        if (track) printf(" %llu %llu %llu %llu", faults.swap, counts[0], counts[1], counts[2]);
        if (io) printf(" %llu %llu %u", reads[0], reads[1], wait);
        putchar('\n');
        usleep(20000);
    }
    return fflush(stdout) != 0;
}
