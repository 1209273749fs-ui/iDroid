// SPDX-License-Identifier: GPL-3.0-or-later
// Single short observation. Run from the iOS cgroup directory.
// Times are CLOCK_MONOTONIC microseconds, matching frame and allocator clocks.
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

static long long now_us(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return -1;
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
int main(void) {
    puts("start_us end_us direct_pages major refault_file full_us free_kib available_kib temp_decic");
    for (int i = 0; i < 80; i++) {
        long long start = now_us(), direct=-1, major=-1, file=-1, full=-1, free_k=-1, avail=-1;
        char line[256];
        int temp=-1;
        FILE *f = fopen("memory.stat","r");
        if (!f) return 2;
        while (fgets(line,sizeof line,f)) {
            sscanf(line,"pgscan_direct %lld",&direct);
            sscanf(line,"pgmajfault %lld",&major);
            sscanf(line,"workingset_refault_file %lld",&file);
        }
        fclose(f);
        f=fopen("/proc/pressure/memory","r");
        if (!f) return 2;
        double avg=-1;
        while (fgets(line,sizeof line,f))
            sscanf(line,"full avg10=%lf avg60=%*s avg300=%*s total=%lld",&avg,&full);
        fclose(f);
        f=fopen("/proc/meminfo","r");
        if (!f) return 2;
        while (fgets(line,sizeof line,f)) {
            sscanf(line,"MemFree: %lld",&free_k);
            sscanf(line,"MemAvailable: %lld",&avail);
        }
        fclose(f);
        f=fopen("/sys/class/power_supply/battery/temp","r");
        if (!f) return 2;
        int ok=fscanf(f,"%d",&temp);
        fclose(f);
        long long end=now_us();
        if (start<0 || end<start || direct<0 || major<0 || file<0 || full<0 ||
            free_k<0 || avail<0 || avg<0 || ok!=1) return 3;
        printf("%lld %lld %lld %lld %lld %lld %lld %lld %d\n",
               start,end,direct,major,file,full,free_k,avail,temp);
        fflush(stdout);
        static int low;
        low=(free_k<65536 && avg>=10) ? low+1 : 0;
        if (temp>=440 || low>=2) return 4;
        usleep(100000);
    }
    return 0;
}
