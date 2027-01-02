// SPDX-License-Identifier: GPL-3.0-or-later

// ikernel: runs one iOS program from the firmware root with this process as its kernel.
//
//   ikernel --root DIR [--direct-lookup] [--log trap,missing,load,vm,path] [-e KEY=VALUE]... /guest/path [args...]
#include <cstdint>
#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "frame_cores.h"
#include "aks.h"
#include "amfi.h"
#include "avc.h"
#include "battery.h"
#include "bluetooth.h"
#include "bluetooth_audio.h"
#include "cache_hold.h"
#include "cellular.h"
#include "cpu_topo.h"
#include "darwin.h"
#include "device_id.h"
#include "diskimage.h"
#include "fileport.h"
#include "fsevents.h"
#include "one_system.h"
#ifdef TIANMEN_LAB
#include "../tianmen/kernel_check.h"
#endif
#include "sensors.h"
#include "gpu.h"
#include "heartbeat.h"
#include "home_cores.h"
#include "motion.h"
#include "hostlink.h"
#include "identity.h"
#include "isa_compat.h"
#include "torch.h"
#include "wifi.h"
#include "commpage.h"
#include "loader.h"
#include "log.h"
#include "path.h"
#include "signals.h"
#include "start_order.h"
#include "threads.h"
#include "tcp_endpoints.h"
#include "ipc.h"
#include "kcdata.h"
#include "launch_services.h"
#include "iokit.h"
#include "sandbox.h"
#include "shm.h"
#include "sysv_sem.h"
#include "sysv_shm.h"
#include "proc.h"
#include "iokit.h"
#include "iosurface.h"
#include "memobj.h"
#include "vm.h"

using namespace idroid;

namespace idroid {
char g_exe_path[1024];
bool g_carplay = false;
}

namespace {

void usage() {
  fprintf(stderr,
          "usage: ikernel --root DIR [--direct-lookup] [--log trap,missing,load,vm,path] [-e KEY=VALUE]... "
          "[--device-model MODEL] [--phone-display WxH@SCALE] [--dynamic-island activities|always] [--panel-port N] [--panel-socket PATH] [--audio-socket PATH] [--panel WxH[@PPI]] [--touch-rotate DEG] [--refresh HZ] [--glass-lead US] [--home-cores] [--home-prime] [--adaptive-phase] [--no-frame-pace] [--serial SERIAL] [--packages] [--tweaks] [--gpu SOCKET | --gpu-record FILE] [--gpu-not PROGRAM]... [--gpu-only PROGRAM]... "
          "[--bluetooth-socket PATH] [--carplay-bluetooth] [--carplay] [--casefold-volume PATH] "
          "[--scratch DIR] [--pacga-trap] [--rcv-spin US] [--battery-socket PATH] [--torch-socket PATH] [--wifi-socket PATH] "
          "[--gamepad SLOT VID PID FLAGS UUID NAME]... [--keyboard SLOT VID PID FLAGS UUID NAME]... [--mouse SLOT VID PID FLAGS UUID NAME]... "
          "[--p-cores PROGRAMS] [--e-cores PROGRAMS] "
          "[--avc-decoder] [--hevc-decoder] [--vp9-decoder] [--av1-decoder] [--video-surfaces] "
          "/guest/program [args...]\n");
  exit(2);
}

uint32_t parse_log(const char* s) {
  uint32_t m = 0;
  struct { const char* n; Log l; } kNames[] = {
      {"trap", Log::kTrap}, {"missing", Log::kMissing}, {"load", Log::kLoad},
      {"vm", Log::kVm}, {"path", Log::kPath}, {"enter", Log::kEnter}, {"caller", Log::kCaller},
      {"frames", Log::kFrames}};
  char buf[256];
  snprintf(buf, sizeof buf, "%s", s);
  char* save = nullptr;
  for (char* tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(nullptr, ",", &save))
    for (auto& n : kNames)
      if (strcmp(tok, n.n) == 0) m |= static_cast<uint32_t>(n.l);
  return m;
}

// Until the guest's handlers are in place: a system call the host's own seccomp filter
// rejects (an Android app's processes run under one) would end the process silently.
void host_rejects_syscall(int, siginfo_t* si, void*) {
  char line[96];
  int n = snprintf(line, sizeof line, "ikernel: the host's seccomp filter rejects system call %d\n", si->si_syscall);
  if (n > 0) {
    const size_t len = static_cast<size_t>(n) >= sizeof line ? sizeof line - 1 : static_cast<size_t>(n);
    if (write(2, line, len) < 0) {}
  }
  _exit(126);
}

}  // namespace

int main(int argc, char** argv) {
#ifdef TIANMEN_LAB
  if (argc > 1 && !strcmp(argv[1], "--tianmen-check"))
    return argc == 3 ? tianmen::receive(argv[2]) : 3;
#endif
  if (argc > 1 && !strcmp(argv[1], "--hold-cache")) return cache_hold::run(argc - 2, argv + 2);
  {
    struct sigaction sa{};
    sa.sa_sigaction = host_rejects_syscall;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSYS, &sa, nullptr);
  }
  const char* root = nullptr;
  const char* device_model = nullptr;
  const char* display = nullptr;
  const char* gpu_record = nullptr;
  const char* gpu_host = nullptr;
  const char* scratch = nullptr;
  const char* fold_volume = nullptr;
  const char* battery_socket = nullptr;
  const char* torch_socket = nullptr;
  const char* wifi_socket = nullptr;
  int first_pid = -1;
  bool packages_enabled = false;
  bool home_placement = false;
  bool refresh_given = false;
  Pace pace = Pace::kFollow;  // of an iPhone Duo's frames (heartbeat.h)
  bool images_in_place = false, cover_borders = false;  // cache_words.h
  bool past_last = false;  // one_system.h
  bool collector = true;
  bool transition_gate = true;
  bool start_order_on = true;
  bool frame_cores_on = true;
  const char* envs[64];
  int nenv = 0;
  envs[nenv++] = "PATH=/usr/bin:/bin:/usr/sbin:/sbin";
  envs[nenv++] = "HOME=/var/root";
  envs[nenv++] = "TMPDIR=/tmp/";
  int i = 1;
  for (; i < argc && argv[i][0] == '-'; ++i) {
    if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
    else if (!strcmp(argv[i], "--direct-lookup")) path::g_direct_lookup = true;
    else if (!strcmp(argv[i], "--avc-decoder")) avc::requested |= avc::kAvc;
    else if (!strcmp(argv[i], "--hevc-decoder")) avc::requested |= avc::kHevc;
    else if (!strcmp(argv[i], "--vp9-decoder")) avc::requested |= avc::kVp9;
    else if (!strcmp(argv[i], "--av1-decoder")) avc::requested |= avc::kAv1;
    else if (!strcmp(argv[i], "--video-surfaces")) avc::surfaces_requested = true;
    else if (!strcmp(argv[i], "--log") && i + 1 < argc) g_log_mask |= parse_log(argv[++i]);
    else if (!strcmp(argv[i], "-e") && i + 1 < argc && nenv < 62) envs[nenv++] = argv[++i];
    else if ((!strcmp(argv[i], "--guest-env") || !strcmp(argv[i], "--system-env")) && i + 1 < argc &&
             proc::g_nguest_env < 16) {
      proc::g_guest_env_all[proc::g_nguest_env] = argv[i][2] == 's';
      proc::g_guest_env[proc::g_nguest_env++] = argv[++i];
    }
    else if (!strcmp(argv[i], "--probe-after") && i + 1 < argc) g_probe_after = static_cast<uint32_t>(atoi(argv[++i]));
    else if (!strcmp(argv[i], "--poke") && i + 1 < argc) {
      char* end;
      uint64_t addr = strtoull(argv[++i], &end, 16);
      if (*end == '=') poke_add(addr, static_cast<uint32_t>(strtoul(end + 1, nullptr, 16)));
    }
    else if (!strcmp(argv[i], "--probe") && i + 1 < argc) {
      char* end;
      uint64_t addr = strtoull(argv[++i], &end, 16);
      int hits = 1, reg = -1;
      long long off = 0, off2 = INT64_MIN;
      if (*end == ':') hits = static_cast<int>(strtol(end + 1, &end, 10));
      if (*end == ':') reg = static_cast<int>(strtol(end + 1, &end, 10));
      if (*end == ':') off = strtoll(end + 1, &end, 16);
      if (*end == ':') off2 = strtoll(end + 1, &end, 16);
      probe_add(addr, hits, reg, off, off2);
    }
    else if (!strcmp(argv[i], "--pid") && i + 1 < argc) first_pid = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--pacga-trap")) isa_compat::set_pacga_stubs(false);
    else if (!strcmp(argv[i], "--device-model") && i + 1 < argc) device_model = argv[++i];
    else if (!strcmp(argv[i], "--phone-display") && i + 1 < argc) display = argv[++i];
    else if (!strcmp(argv[i], "--dynamic-island") && i + 1 < argc) {
      const char* how = argv[++i];
      if (strcmp(how, "always") && strcmp(how, "activities")) usage();
      iokit::g_dynamic_island = true;
    }
    else if (!strcmp(argv[i], "--panel-port") && i + 1 < argc) hostlink::g_port = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--panel-socket") && i + 1 < argc) {
      const char* path = argv[++i];
      hostlink::g_panel_socket = *path ? path : nullptr;
    }
    else if (!strcmp(argv[i], "--audio-socket") && i + 1 < argc) {
      const char* path = argv[++i];
      hostlink::g_audio_socket = *path ? path : nullptr;
    }
    else if (!strcmp(argv[i], "--panel") && i + 1 < argc) {
      unsigned pw = 0, ph = 0, ppi = 0;
      const int n = sscanf(argv[++i], "%ux%u@%u", &pw, &ph, &ppi);
      if (n >= 2 && pw >= 320 && pw <= 4096 && ph >= 320 && ph <= 4096) {
        iokit::g_panel_width = pw;
        iokit::g_panel_height = ph;
        if (n == 3 && ppi >= 120 && ppi <= 1000) iokit::g_panel_ppi = ppi;
      }
    }
    else if (!strcmp(argv[i], "--bluetooth-socket") && i + 1 < argc) bluetooth::socket_path = argv[++i];
    else if (!strcmp(argv[i], "--carplay")) g_carplay = true;
    else if (!strcmp(argv[i], "--carplay-bluetooth")) bluetooth::wireless_iap = true;
    else if (!strcmp(argv[i], "--battery-socket") && i + 1 < argc) battery_socket = argv[++i];
    else if (!strcmp(argv[i], "--touch-rotate") && i + 1 < argc) {
      const int deg = atoi(argv[++i]);
      if (deg == 0 || deg == 90 || deg == 180 || deg == 270) iokit::g_touch_rotate = deg;
    }
    else if (!strcmp(argv[i], "--torch-socket") && i + 1 < argc) torch_socket = argv[++i];
    else if (!strcmp(argv[i], "--wifi-socket") && i + 1 < argc) wifi_socket = argv[++i];
    else if ((!strcmp(argv[i], "--keyboard") || !strcmp(argv[i], "--mouse") || !strcmp(argv[i], "--gamepad")) &&
             i + 6 < argc) {
      bool mouse = !strcmp(argv[i], "--mouse"), pad = !strcmp(argv[i], "--gamepad");
      unsigned slot = atoi(argv[i + 1]);
      if (slot >= (pad ? hostlink::kGamepads : mouse ? hostlink::kMice : hostlink::kKeyboards)) usage();
      auto& k = (pad ? hostlink::boot_gamepads : mouse ? hostlink::boot_mice : hostlink::boot_keyboards)[slot];
      k.vendor = atoi(argv[i + 2]);
      k.product = atoi(argv[i + 3]);
      k.flags = atoi(argv[i + 4]);
      snprintf(k.uuid, sizeof k.uuid, "%s", argv[i + 5]);
      const char* name = argv[i + 6];
      size_t length = strnlen(name, sizeof k.name - 1);
      while (length && (name[length] & 0xc0) == 0x80) --length;
      memcpy(k.name, name, length);
      k.name[length] = 0;
      i += 6;
    }
    else if (!strcmp(argv[i], "--serial") && i + 1 < argc) iokit::set_serial(argv[++i]);
    else if (!strcmp(argv[i], "--refresh") && i + 1 < argc) {
      // The panel's refresh rate. The framebuffer here reports no timing of its own, so Core
      // Animation takes its display's beat from its default (60 a second) or from this
      // variable of its render server's environment; its clients learn the rate from the
      // server. Where the screen tells when each swap was on the glass, the beat keeps this
      // rate and takes the screen's phase and exact period (kernel/iokit.cpp, the display's
      // frame info).
      const int hz = atoi(argv[++i]);
      if (hz >= 10 && hz <= 240) {
        hostlink::g_refresh_hz = hz;
        refresh_given = true;
      }
    }
    else if (!strcmp(argv[i], "--half-refreshes")) pace = Pace::kHalf;
    else if (!strcmp(argv[i], "--fixed-refresh")) pace = Pace::kFixed;
    else if (!strcmp(argv[i], "--images-in-place")) images_in_place = true;
    else if (!strcmp(argv[i], "--cover-borders")) cover_borders = true;
    else if (!strcmp(argv[i], "--held-upright")) iokit::g_held_upright = true;
    else if (!strcmp(argv[i], "--past-last-system")) past_last = true;
    else if (!strcmp(argv[i], "--no-collector")) collector = false;
    else if (!strcmp(argv[i], "--glass-lead") && i + 1 < argc) iokit::g_glass_lead_us = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--home-cores")) home_placement = true;
    else if (!strcmp(argv[i], "--home-prime")) home_placement = home_cores::sliding = true;
    else if (!strcmp(argv[i], "--no-ui-prime")) proc::g_keep_prime = false;
    else if (!strcmp(argv[i], "--no-app-cap")) proc::g_cap_app_workers = false;
    else if (!strcmp(argv[i], "--no-motion-cap")) proc::g_calm_apps = false;
    else if (!strcmp(argv[i], "--no-snapshots-behind")) proc::g_snapshots_behind = false;
    else if (!strcmp(argv[i], "--no-transition-gate")) transition_gate = false;
    else if (!strcmp(argv[i], "--no-start-order")) start_order_on = false;
    else if (!strcmp(argv[i], "--no-frame-cores")) frame_cores_on = false;
    else if (!strcmp(argv[i], "--no-kept-cache-data")) loader::g_keep_cache_data = false;
    else if (!strcmp(argv[i], "--no-sched-pick")) threads::g_sched_pick = false;
    else if (!strcmp(argv[i], "--home-log")) proc::g_home_log = true;
    else if (!strcmp(argv[i], "--adaptive-phase")) iokit::g_adaptive_phase = true;
    else if (!strcmp(argv[i], "--planes") && i + 1 < argc) {
      const char* planes = argv[++i];
      iokit::g_planes = planes[0] >= '2' && planes[0] <= '4' ? planes[0] - '0' : 1;
      iokit::g_planes_turn = iokit::g_planes > 1 && planes[1] == 'r';
    }
    else if (!strcmp(argv[i], "--swaps-pending") && i + 1 < argc) iokit::g_swaps_pending_most = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--no-frame-pace")) iokit::g_frame_pace = false;
    else if (!strcmp(argv[i], "--gpu-record") && i + 1 < argc) gpu_record = argv[++i];
    else if (!strcmp(argv[i], "--gpu") && i + 1 < argc) gpu_host = argv[++i];
    else if (!strcmp(argv[i], "--gpu-only") && i + 1 < argc) gpu::allow_only(argv[++i]);
    else if (!strcmp(argv[i], "--gpu-not") && i + 1 < argc) gpu::keep_from(argv[++i]);
    else if (!strcmp(argv[i], "--scratch") && i + 1 < argc) scratch = argv[++i];
    else if (!strcmp(argv[i], "--casefold-volume") && !fold_volume && i + 1 < argc) fold_volume = argv[++i];
    else if (!strcmp(argv[i], "--packages")) packages_enabled = true;
    else if (!strcmp(argv[i], "--tweaks")) proc::g_tweaks_enabled = true;
    else if (!strcmp(argv[i], "--p-cores") && i + 1 < argc) proc::g_p_core_programs = argv[++i];
    else if (!strcmp(argv[i], "--e-cores") && i + 1 < argc) proc::g_e_core_programs = argv[++i];
    else if (!strcmp(argv[i], "--no-qos-nice")) threads::g_qos_nice = false;
    else if (!strcmp(argv[i], "--rcv-spin") && i + 1 < argc) {
      const int us = atoi(argv[++i]);
      shm::g_spin_cap_us = us <= 0 ? 0 : us > 10000 ? 10000 : static_cast<uint32_t>(us);
    }
    else if (!strcmp(argv[i], "--only") && i + 1 < argc) snprintf(g_log_only, sizeof g_log_only, "%s", argv[++i]);
    else usage();
  }
  if (!root || i >= argc) usage();
  // With one CPU what a watcher waits for can only come once it stops.
  if (sysconf(_SC_NPROCESSORS_ONLN) <= 1) shm::g_spin_cap_us = 0;
  proc::g_packages_enabled = packages_enabled;
  proc::g_tweaks_enabled = proc::g_tweaks_enabled && packages_enabled;
  if (packages_enabled) {
    envs[0] = "PATH=/var/jb/usr/bin:/var/jb/bin:/var/jb/usr/sbin:/var/jb/sbin:/usr/bin:/bin:/usr/sbin:/sbin";
  }
  const char* program = argv[i];
  snprintf(g_exe_path, sizeof g_exe_path, "%s", program);

  rlimit was, files;
  bool have_limits = fileport::raise_open_files(was, files);
  log_init();
  if (!have_limits) logf("ikernel: cannot read open-file limit");
  else if (files.rlim_cur != was.rlim_cur || files.rlim_cur <= fileport::kPrivate)
    logf("ikernel: open files per process: %llu, was %llu%s",
         static_cast<unsigned long long>(files.rlim_cur), static_cast<unsigned long long>(was.rlim_cur),
         files.rlim_cur <= fileport::kPrivate ? ": too few for fileports" : "");
  // Before anything of the root is written. A --scratch run or a single program is no system.
  if (!scratch && !strcmp(program, "/sbin/launchd")) {
    int lock = -1;
    const auto taken = one_system::take(root, past_last ? 1000 : 5000, fileport::kPrivate, past_last, &lock);
    switch (taken) {
      case one_system::Taken::kPast:
        logf("ikernel: what is left of the last system in %s is ending in the kernel: past it", root);
        [[fallthrough]];
      case one_system::Taken::kYes: fileport::keep_lock(lock); break;
      case one_system::Taken::kNoLock:
        logf("ikernel: cannot tell whether another system runs in %s: %s", root, strerror(errno));
        break;
      case one_system::Taken::kFailed:
        logf("ikernel: the lock beside %s was not kept (%s): not starting without it", root, strerror(errno));
        return 3;
      case one_system::Taken::kHeld:
        logf("ikernel: a process of the last system in %s has not ended: not starting another, it would "
             "ruin its files", root);
        return 3;
    }
  }
  threads::qos_nice_init();
  if (scratch) path::set_shm_parent(scratch);
  path::set_root(root);
  {
    const bool known = cache_words_known(identity::get().machine, identity::get().os_build);
    g_copy_images_once = known && !images_in_place;
    g_border_of_its_own_screen = known && !cover_borders;
  }
  if (refresh_given) {
    static char beat[40];
    const char* machine = identity::get().machine;
    g_pace = pace_for(machine, identity::get().os_build, pace);
    const int rate = heartbeat_rate(machine, hostlink::g_refresh_hz, g_pace);
    snprintf(beat, sizeof beat, "CA_HEARTBEAT_RATE=%d", rate);
    proc::g_panel_env = beat;
    if (adaptive_panel(machine) && g_pace == Pace::kFixed) {
      proc::g_refresh_env = kWholeRefreshes;
      logf("ikernel: display counts in whole refreshes, %d a second", rate);
    } else if (g_pace == Pace::kFollow) {
      proc::g_refresh_env = kUnstatedAtFull;
      logf("ikernel: display follows what is drawn, up to %d a second", hostlink::g_refresh_hz);
    }
    if (rate != hostlink::g_refresh_hz)
      logf("ikernel: display beat %d a second for a %d Hz screen", rate, hostlink::g_refresh_hz);
  }
  if (bluetooth::socket_path) {
    // Keep the idle VM fallback for other roots or a developer's own transport.
    const auto& model = identity::get();
    if (!bluetooth::supported(model.machine, model.os_build, bluetooth::socket_path))
      bluetooth::socket_path = nullptr;
    for (int j = 0; j < proc::g_nguest_env; ++j)
      if (!strncmp(proc::g_guest_env[j], "BT_HCI_TRANSPORT=", sizeof("BT_HCI_TRANSPORT=") - 1))
        bluetooth::socket_path = nullptr;
    bluetooth::duo_setup = bluetooth::socket_path &&
                           !strcmp(model.machine, "iPhone19,4") &&
                           !strcmp(model.os_build, "24B91034");
  }
  if (g_carplay) {
    g_carplay = bluetooth::socket_path && wifi_socket && !scratch && identity::phone() &&
                !strcmp(program, "/sbin/launchd");
    if (g_carplay) bluetooth::wireless_iap = true;
  }
  if (device_model && !identity::configure_device_model(device_model)) usage();
  if (display) {
    if (!identity::configure_display(display)) usage();
    // 和 --panel 共用显示时序更新，避免缩放后仍上报固件的原始尺寸。
    const auto& phone = identity::get();
    iokit::g_panel_width = phone.panel_width;
    iokit::g_panel_height = phone.panel_height;
    iokit::g_panel_ppi = phone.panel_ppi;
  }
  // Determine System-volume seal policy once from the host-selected guest root and preserve
  // it across all guest fork/exec calls (never derived from guest Mach-O metadata).
  darwin::g_macos_ssv = identity::mac();
  if (fold_volume && !trap::set_casefold_volume(fold_volume)) {
    logf("ikernel: --casefold-volume requires a casefold directory under /Users/darwin/");
    return 2;
  }
  // Load or persist the per-installation AppleKeyStore master key outside the canonical guest
  // rootfs once before the first fork so every guest process shares the same key material.
  // Keep aks.key alongside the Data volume when migrating an installation; legacy plaintext
  // envelopes remain readable without authentication for pre-existing Data volumes.
  if (!aks::init_master_key(path::root(), scratch)) {
    logf("ikernel: cannot initialize AppleKeyStore master key beside %s (errno %d)", path::root(), errno);
  }
  // Load or generate the installation's persistent device identity once before the first fork
  // so IOKit, gethostuuid(), and network interfaces all agree.
  device_id::init();
  if (!scratch) device_id::sync_mobilegestalt_cache(root);
  {
    // The volume link's socket, beside the root (the app's files directory): a filesystem
    // socket there is this app's alone, its directory being 0700.
    std::string d(root);
    size_t slash = d.find_last_of('/');
    if (slash != std::string::npos) d.resize(slash);
    hostlink::g_volume_socket = strdup((d + "/volume.sock").c_str());
  }
  if (identity::ios() && !scratch) {
    // MobileGestalt caches its answers, main-screen-width, -height and -scale among them, and
    // rebuilds the cache only for a new build (its CacheVersion), as a phone's screen never
    // changes. iDroid's does (--phone-display): SpringBoard would lay the home screen out for
    // the cached screen (icons of a 320-point layout on a 390-point screen). The cache is
    // dropped when the display, whether it has a Dynamic Island (--dynamic-island, the
    // device tree's shape of it), or the overridden --device-model differs from the last
    // boot's, recorded beside the root. The display is the one IOKit describes: --panel's
    // where it is given.
    const auto& phone = identity::get();
    const unsigned width = iokit::g_panel_width ? iokit::g_panel_width : phone.panel_width;
    const unsigned height = iokit::g_panel_height ? iokit::g_panel_height : phone.panel_height;
    identity::sync_mobilegestalt_mode(root, width, height, iokit::g_dynamic_island);
  }
  {
    // A boot starts with no POSIX shared memory objects.
    const char* cmd = path::shm_dir();
    if (DIR* d = opendir(cmd)) {
      while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        char f[path::kMax + 300];
        snprintf(f, sizeof f, "%s/%s", cmd, e->d_name);
        unlink(f);
      }
      closedir(d);
    }
  }
  cpu_topo::init();
  if (shm::g_spin_cap_us) logf("ikernel: a thread that watches for work does it %s", shm::watch_rests());
  shm::init();
  shm::init_watches();
  path::init_root_cache_gen(shm::make<std::atomic<uint32_t>>());
  if (home_placement && cpu_topo::info().heterogeneous && cpu_topo::info().p_cpus >= 2)
    home_cores::until = shm::make<std::atomic<uint32_t>>();
  if (home_cores::until && frame_cores_on) frame_cores::until = shm::make<std::atomic<uint32_t>>();
  if (proc::g_calm_apps) motion::until = shm::make<std::atomic<uint32_t>>();
  if (proc::g_calm_apps && transition_gate) {
    motion::first_until = shm::make<std::atomic<uint32_t>>();
    motion::tell_switches(hostlink::g_panel_socket);
  }
  if (start_order_on) {
    start_order::began = shm::make<std::atomic<int64_t>>();
    start_order::began->store(start_order::coarse_ms(), std::memory_order_relaxed);
  }
  sandbox::init();
  if (bluetooth::socket_path) bluetooth::audio::init();
  trap::init_status_lock();  // serialize file status flag updates across guest processes
  hostlink::init_brightness();  // before fork: guest backlight publishes into shm for the panel
  hostlink::init();
  trap::init_ino_cache();  // before the first fork: shared fsgetpath/openbyid inode cache
  // The disk images' volumes an earlier boot left: gone. Only by the macOS system's own boot
  // (not a --scratch run or a single program beside a running guest, whose volumes they are).
  if (identity::mac() && !scratch && !strcmp(program, "/sbin/launchd")) diskimage::boot();
  // Likewise only by iOS's own boot: the mark of an lsd ended while it loaded its database.
  if (identity::ios() && !scratch && !strcmp(program, "/sbin/launchd") &&
      launch_services::forget_interrupted_load(path::root()) > 0)
    logf("ikernel: removed the mark of an unfinished LaunchServices database load");
  trap::init_boot_session();
  {
    const std::string amfi_path = amfi::state_path_for(path::root(), scratch);
    if (!amfi::init_state(shm::make<amfi::State>(), amfi_path.c_str(),
                          strcmp(program, "/sbin/launchd") == 0)) {
      logf("ikernel: cannot read or clear AMFI boot mode state at %s (errno %d)",
           amfi_path.c_str(), errno);
    }
  }
  iokit::init_panel_power();
  battery::init();  // before the first fork: every guest process reads the same report
  cellular::init();  // the same for the phone's SIM cards
  sensors::init();  // the same for location fixes
  wifi::init();
  torch::init();  // before the first fork: shared torch state and requests
  if (wifi_socket) wifi::enable();
  // Start host link listeners before the rest of kernel setup so Android providers
  // connect and send their initial reports while IOKit, IPC, GPU, and VM initialize.
  const bool wait_battery = battery_socket && hostlink::serve_battery(battery_socket);
  if (wait_battery) battery::enable();
  const bool wait_wifi = wifi_socket && hostlink::serve_wifi(wifi_socket);
  if (torch_socket) hostlink::serve_torch(torch_socket);
  iokit::init();
  // launchd is pid 1; other first programs (tests) get an ordinary pid, since pid 1
  // makes dyld point stdin/stdout/stderr at /dev/null.
  if (first_pid < 0) first_pid = strcmp(program, "/sbin/launchd") == 0 ? 1 : 100;
  ipc::init(first_pid);
  proc::init_first(first_pid);
  sysv_sem::init();
  sysv_shm::init();
  proc::load_tweak_daemons();
  fileport::init();
  fsevents::init();
  if (darwin::g_macos_ssv) tcp_endpoints::init();
  memobj::init();
  kcdata::init();
  if (collector && first_pid == 1) memobj::start_collector();
  iosurface::init();
  iokit::init_input();
  // A GPU device recorded on a host: the accelerator Metal finds answers for it.
  if (gpu_host ? !gpu::use_host(gpu_host) : gpu_record && !gpu::use_record(gpu_record)) exit(2);
  // A boot: CoreVideo's rows at the alignment IOSurface's are, before cfprefsd starts.
  if (first_pid == 1) gpu::write_corevideo_alignment();
  vm::reserve_all();
  if (wait_battery || wait_wifi) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    if (wait_battery && !battery::wait_for_report_until(deadline))
      logf("ikernel: battery link: no initial reading");
    if (wait_wifi && !wifi::wait_for_report_until(deadline))
      logf("ikernel: wifi link: no initial reading");
  }
  // Android's Zygote starts app processes with umask 0077; XNU's PID 1 starts with CMASK
  // (0022). Reset it right before entering the guest so daemons like macOS's installd do not
  // create /Applications folders as 0700 root:wheel (unreadable by user darwin).
  umask(0022);
  install_signal_handlers();
  install_seccomp();
  // Load launchdhook-idroid.dylib into PID 1 (/sbin/launchd) on iOS/tvOS when present,
  // aligning with vphone-cli's LaunchHook -> SystemHook injection chain.
  static std::string launchd_insert_env;
  if (first_pid == 1 && !identity::mac()) {
    char hook_host[path::kMax];
    if (path::resolve("/usr/lib/launchdhook-idroid.dylib", true, hook_host) == 0 &&
        access(hook_host, R_OK) == 0) {
      int insert_idx = -1;
      for (int e = 0; e < nenv; ++e) {
        if (envs[e] && strncmp(envs[e], "DYLD_INSERT_LIBRARIES=", 22) == 0) {
          insert_idx = e;
          break;
        }
      }
      if (insert_idx >= 0) {
        if (strstr(envs[insert_idx] + 22, "/usr/lib/launchdhook-idroid.dylib") == nullptr) {
          launchd_insert_env = std::string("DYLD_INSERT_LIBRARIES=/usr/lib/launchdhook-idroid.dylib:") +
                               (envs[insert_idx] + 22);
          envs[insert_idx] = launchd_insert_env.c_str();
        }
      } else if (nenv < 31) {
        envs[nenv++] = "DYLD_INSERT_LIBRARIES=/usr/lib/launchdhook-idroid.dylib";
      }
    }
  }
  envs[nenv] = nullptr;
  char* gargv[64];
  int gargc = 0;
  for (int k = i; k < argc && gargc < 63; ++k) gargv[gargc++] = argv[k];
  gargv[gargc] = nullptr;
  proc::exec_image(program, program, gargv, envs);
}
