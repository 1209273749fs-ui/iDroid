// SPDX-License-Identifier: GPL-3.0-or-later

// Where the GPU's time and the memory's go, from the hardware's own counters, through Arm's
// libGPUCounters (MIT). They are the whole GPU's: Android's pictures count as iDroid's do, so only
// runs of the same scene are compared. Run as root, by hand or by a test script:
//   libidroidgpucounters.so [SECONDS [MILLISECONDS between samples]]
// A line a sample, tab separated, then the whole run's. What this GPU or its driver does not give is
// named and left out, and never written as a zero. Counting keeps the GPU from some of its sleep:
// the power of a run with it is not compared with one without.
#include <hwcpipe/gpu.hpp>
#include <hwcpipe/hwcpipe_counter.h>
#include <hwcpipe/sampler.hpp>

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <unistd.h>
#include <vector>

namespace {

struct Column {
  hwcpipe_counter id;
  const char* name;
  double total;
  bool lost;  // one of its values could not be read: its total says nothing
};

// Counts and no rates: a rate is made of the sums below, and is right for any length of time.
Column kColumns[] = {
    {MaliGPUActiveCy, "gpu_active_cy", 0, false},         // some work on the GPU
    {MaliAnyActiveCy, "shader_any_cy", 0, false},         // of each shader core, added up over the cores
    {MaliCoreActiveCy, "shader_programs_cy", 0, false},   // the same, while programs run on it
    {MaliMainActiveCy, "main_phase_cy", 0, false},        // the same, of fragments
    {MaliTilerActiveCy, "tiler_active_cy", 0, false},     // geometry
    {MaliMainQueueJob, "render_passes", 0, false},        // fragment jobs: what a render target's change costs
    {MaliCompQueueJob, "compute_jobs", 0, false},
    {MaliExtBusRdBy, "ram_read_bytes", 0, false},
    {MaliExtBusWrBy, "ram_write_bytes", 0, false},
    {MaliExtBusRdStallCy, "ram_read_stall_cy", 0, false},
    {MaliExtBusWrStallCy, "ram_write_stall_cy", 0, false},
    {MaliFragMainPassStallCy, "main_pass_stall_cy", 0, false},
    {MaliGPUPix, "pixels_about", 0, false},               // regions of 64x64 that were drawn in, whole
    {MaliFragTile, "tiles", 0, false},
    {MaliFragTileKill, "tile_quarters_unchanged", 0, false},  // drawn and not written, being the same as before
    {MaliL2CacheFlush, "l2_flushes", 0, false},
    {MaliTexFiltIssueCy, "texture_cy", 0, false},
};

volatile sig_atomic_t stop_asked;
void on_stop(int) { stop_asked = 1; }
// The library waits for the driver's sample without an end of its own.
void on_stuck(int) {
  static const char kSay[] = "gpu-counters: the driver did not answer: given up\n";
  (void)!write(2, kSay, sizeof kSay - 1);
  _exit(4);
}

int64_t boot_ns() {
  timespec t;
  clock_gettime(CLOCK_BOOTTIME, &t);  // perfetto's clock
  return t.tv_sec * 1000000000LL + t.tv_nsec;
}

void sleep_until(int64_t ns) {
  const timespec t{static_cast<time_t>(ns / 1000000000), static_cast<long>(ns % 1000000000)};
  while (!stop_asked && clock_nanosleep(CLOCK_BOOTTIME, TIMER_ABSTIME, &t, nullptr) == EINTR) {
  }
}

double number(const hwcpipe::counter_sample& s) {
  return s.type == hwcpipe::counter_sample::type::float64 ? s.value.float64 : static_cast<double>(s.value.uint64);
}

int fail(const char* what, const std::error_code& ec) {
  fprintf(stderr, "gpu-counters: %s: %s\n", what, ec ? ec.message().c_str() : "no reason given");
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  const double seconds = argc > 1 ? atof(argv[1]) : 10;
  const double every = argc > 2 ? atof(argv[2]) : 100;
  if (!(seconds > 0 && seconds <= 3600 && every >= 2 && every <= 10000)) {
    fprintf(stderr, "usage: %s [SECONDS [MILLISECONDS between samples, 2 to 10000]]\n", argv[0]);
    return 2;
  }
  signal(SIGALRM, on_stuck);
  alarm(static_cast<unsigned>(seconds) + 10);
  if (access("/dev/mali0", R_OK | W_OK)) {
    fprintf(stderr, "gpu-counters: /dev/mali0: %s\n", strerror(errno));
    return 1;
  }
  const hwcpipe::gpu gpu(0);
  if (!gpu) {
    fprintf(stderr, "gpu-counters: /dev/mali0 is no GPU that this library knows, or does not say what it is\n");
    return 1;
  }
  hwcpipe::sampler_config config(gpu);
  std::vector<Column*> columns;
  for (Column& c : kColumns) {
    if (const auto ec = config.add_counter(c.id))
      printf("# not given by this GPU: %s (%s)\n", c.name, ec.message().c_str());
    else
      columns.push_back(&c);
  }
  if (columns.empty()) return fail("counters", {});
  hwcpipe::sampler<> sampler(config);
  if (!sampler) return fail("the GPU is known, but its driver gives no counters to this program", {});
  if (const auto ec = sampler.start_sampling()) return fail("start", ec);

  signal(SIGINT, on_stop), signal(SIGTERM, on_stop);
  printf("# cores %llu, bus %llu bits\nboot_ms\tms", static_cast<unsigned long long>(gpu.num_shader_cores()),
         static_cast<unsigned long long>(gpu.bus_width()));
  for (const Column* c : columns) printf("\t%s", c->name);
  printf("\n");

  const int64_t step = static_cast<int64_t>(every * 1e6);
  // The first sample only begins the count. So does the one after a sample that was lost: whether it
  // has what the lost one left out depends on where that failed. The time of neither is counted.
  if (const auto ec = sampler.sample_now()) return fail("first sample", ec);
  const int64_t from = boot_ns(), until = from + static_cast<int64_t>(seconds * 1e9);
  int64_t last = from, due = from, counted = 0;
  int missed = 0, in_a_row = 0, taken = 0;
  while (!stop_asked && boot_ns() < until) {
    due += step;
    if (due < boot_ns()) due = boot_ns();  // late: no burst of short samples after it
    sleep_until(due);
    if (sampler.sample_now()) {
      ++missed;
      if (++in_a_row >= 20) break;
      continue;
    }
    const int64_t now = boot_ns();
    const bool whole = in_a_row == 0;
    in_a_row = 0;
    if (whole) {
      printf("%lld\t%.1f", static_cast<long long>(now / 1000000), (now - last) / 1e6);
      for (Column* c : columns) {
        hwcpipe::counter_sample s;
        if (sampler.get_counter_value(c->id, s)) {
          c->lost = true;
          printf("\t-");
        } else {
          c->total += number(s);
          printf("\t%.0f", number(s));
        }
      }
      printf("\n");
      counted += now - last, ++taken;
    } else {
      printf("# a gap of %.1f ms, not counted\n", (now - last) / 1e6);
    }
    last = now;
  }
  if (const auto ec = sampler.stop_sampling()) fprintf(stderr, "gpu-counters: stop: %s\n", ec.message().c_str());
  const double span = counted / 1e9;
  if (!taken || span <= 0) return fail("no sample was had", {});
  printf("# %d samples, %d lost, %.2f s counted of %.2f. A second:\n", taken, missed, span, (boot_ns() - from) / 1e9);
  const bool enough = counted >= (until - from) / 10 * 9 || stop_asked;
  if (!enough) printf("# INCOMPLETE: not to be compared with another run\n");
  for (const Column* c : columns)
    if (c->lost) printf("# %-24s not read\n", c->name);
    else printf("# %-24s %.4g\n", c->name, c->total / span);
  // -1: not given.
  const auto total = [&](hwcpipe_counter id) {
    for (const Column* c : columns)
      if (c->id == id) return c->lost ? -1.0 : c->total;
    return -1.0;
  };
  const auto share = [](const char* what, double part, double whole) {
    if (part >= 0 && whole > 0) printf("# %s: %.1f %%\n", what, 100 * part / whole);
  };
  const double active = total(MaliGPUActiveCy), cores = static_cast<double>(gpu.num_shader_cores());
  // Arm's own formulas for this GPU (derived_functions.cpp: ClockRatioSC, CoreUtil, TilerUtil,
  // FragMainPassStallRate, FragTileKillRate, whose kills are counted in quarters of a tile).
  share("shader cores' clock, of the GPU's", total(MaliAnyActiveCy), active * cores);
  share("shader cores with programs running, of their active time", total(MaliCoreActiveCy), total(MaliAnyActiveCy));
  share("geometry at work, of the GPU's active time", total(MaliTilerActiveCy), active);
  share("fragments that wait for the prepass", total(MaliFragMainPassStallCy), total(MaliMainActiveCy));
  share("tiles not written, being unchanged", total(MaliFragTileKill), 4 * total(MaliFragTile));
  const double read = total(MaliExtBusRdBy), write = total(MaliExtBusWrBy), pixels = total(MaliGPUPix);
  if (read >= 0 && write >= 0)
    printf("# RAM: %.2f GB/s read, %.2f GB/s written\n", read / span / 1e9, write / span / 1e9);
  // The Duo's inner display; off-screen passes count too, so this is how often its area is drawn.
  if (pixels >= 0) printf("# pixels: about %.1f times 2007x2853 a second\n", pixels / span / (2007.0 * 2853));
  return enough ? 0 : 3;
}
