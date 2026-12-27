// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <vector>
#include "network_route.h"

namespace idroid::trap {

// The guest route socket is a datagram socket connected to itself. Keep no
// private descriptors across guest spawn/exec. All operations use g_necp_lock.
class RouteListeners {
  struct Listener {
    dev_t dev;
    ino_t ino;
    std::vector<int> fds;
    NetworkRoute last;
  };
  std::vector<Listener> listeners;

 public:
  bool empty() const { return listeners.empty(); }

  void closed(int fd) {
    for (auto& l : listeners) std::erase(l.fds, fd);
    std::erase_if(listeners, [](const Listener& l) { return l.fds.empty(); });
  }

  void after_exec() {
    for (auto& l : listeners)
      std::erase_if(l.fds, [](int fd) {
        int flags = fcntl(fd, F_GETFD);
        return flags < 0 || (flags & FD_CLOEXEC);
      });
    std::erase_if(listeners, [](const Listener& l) { return l.fds.empty(); });
  }

  void opened(int fd, NetworkRoute current) {
    closed(fd);
    struct stat st{};
    if (!fstat(fd, &st) && S_ISSOCK(st.st_mode))
      listeners.push_back({st.st_dev, st.st_ino, {fd}, current});
  }

  void duplicated(int from, int to) {
    if (from == to) return;
    closed(to);
    for (auto& l : listeners)
      if (std::find(l.fds.begin(), l.fds.end(), from) != l.fds.end()) {
        l.fds.push_back(to);
        return;
      }
  }

  template<class Encode>
  void update(NetworkRoute route, Encode encode) {
    uint8_t msg[136]{};
    bool encoded = false;
    for (auto& l : listeners) {
      if (l.last == route) continue;
      if (!encoded) {
        encode(msg, route);
        encoded = true;
      }
      for (auto it = l.fds.begin(); it != l.fds.end();) {
        // Pin before checking identity: dup2 may have replaced the guest fd.
        int pin = fcntl(*it, F_DUPFD_CLOEXEC, 0);
        if (pin < 0 && errno != EBADF) break;
        struct stat st{};
        if (pin >= 0 && !fstat(pin, &st) && S_ISSOCK(st.st_mode) &&
            st.st_dev == l.dev && st.st_ino == l.ino) {
          if (send(pin, msg, sizeof msg, MSG_DONTWAIT | MSG_NOSIGNAL) == sizeof msg)
            l.last = route;
          close(pin);
          break;  // aliases share a receive queue
        }
        if (pin >= 0) close(pin);
        it = l.fds.erase(it);
      }
    }
    std::erase_if(listeners, [](const Listener& l) { return l.fds.empty(); });
  }
};

}  // namespace idroid::trap
