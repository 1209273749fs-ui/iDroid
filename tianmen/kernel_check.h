// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../kernel/one_system.h"
#include "../kernel/fileport.h"
#include <poll.h>

namespace tianmen {
// Lab-only parent/child protocol. Never fall through to guest startup.
// The parent sends the open lock on descriptor 3, not an unlocked path.
inline int receive(const char* root) {
    using namespace idroid;
    constexpr int inherited = 3;
    char* resolved = realpath(root, nullptr);
    if (!resolved) return 3;
    const std::string canonical(resolved);
    free(resolved);
    if (canonical != root || canonical == "/") return 3;
    const std::string path = canonical + ".in-use";
    struct stat folder{}, sibling{}, got{};
    if (lstat(root, &folder) || !S_ISDIR(folder.st_mode) || folder.st_uid != getuid() ||
        (folder.st_mode & 0007) || lstat(path.c_str(), &sibling) || fstat(inherited, &got) ||
        !S_ISREG(got.st_mode) || got.st_nlink != 1 || got.st_uid != getuid() ||
        got.st_dev != sibling.st_dev || got.st_ino != sibling.st_ino) return 3;

    // A fresh open must conflict before we touch the inherited description.
    int other = open(path.c_str(), O_RDWR | O_NOFOLLOW | O_CLOEXEC);
    if (other < 0) return 3;
    const bool busy = flock(other, LOCK_EX | LOCK_NB) < 0 && errno == EWOULDBLOCK;
    close(other);
    if (!busy || flock(inherited, LOCK_EX | LOCK_NB)) return 3;
    rlimit before{}, after{};
    if (!fileport::raise_open_files(before, after)) return 3;
    int owned = fcntl(inherited, F_DUPFD_CLOEXEC, fileport::kPrivate);
    if (owned < 0) return 3;
    close(inherited);
    fileport::keep_lock(owned);
    if (!fileport::is_lock(owned) || write(STDOUT_FILENO, "R", 1) != 1) return 4;
    pollfd input{STDIN_FILENO, POLLIN, 0};
    char command;
    if (poll(&input, 1, 5000) != 1 || read(STDIN_FILENO, &command, 1) != 1 ||
        command != 'Q') return 4;
    return 0;
}
}  // namespace tianmen
