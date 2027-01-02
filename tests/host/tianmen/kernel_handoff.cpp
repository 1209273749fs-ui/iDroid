// SPDX-License-Identifier: GPL-3.0-or-later
// Run in a disposable shell-owned directory, with a TIANMEN_LAB ikernel.
#include "../../../kernel/one_system.h"
#include <sys/socket.h>
#include <sys/wait.h>
#include <signal.h>
#include <poll.h>
#include <cassert>

using namespace idroid::one_system;
enum class Mode { Normal, ChildDies, Disconnect, WrongFile, NotLocked, SeparateOpen, NoExe };

static int acquire(const char* root) {
    int fd = -1;
    assert(take(root, 0, 32, false, &fd) == Taken::kYes);
    return fd;
}

static void run(const char* root, Mode mode) {
    const std::string path = std::string(root) + ".in-use";
    const int lock = acquire(root);
    int transfer = lock;
    if (mode == Mode::WrongFile) transfer = open("/dev/null", O_RDONLY);
    if (mode == Mode::NotLocked || mode == Mode::SeparateOpen)
        transfer = open(path.c_str(), O_RDWR | O_CLOEXEC);
    assert(transfer >= 0);
    if (mode == Mode::NotLocked) assert(close(lock) == 0);
    int pipe[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pipe) == 0);
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        close(pipe[0]);
        assert(dup2(pipe[1], STDIN_FILENO) == 0 && dup2(pipe[1], STDOUT_FILENO) == 1);
        close(pipe[1]);
        assert(dup2(transfer, 3) == 3 && fcntl(3, F_SETFD, 0) == 0);
        execl(mode == Mode::NoExe ? "./absent" : "./ikernel", "ikernel",
              "--tianmen-check", root, (char*)nullptr);
        _exit(42);
    }
    close(pipe[1]);
    if (transfer != lock) close(transfer);
    pollfd p{pipe[0], POLLIN, 0};
    assert(poll(&p, 1, 4000) == 1);
    char response;
    ssize_t n = read(pipe[0], &response, 1);
    bool ok = mode == Mode::Normal || mode == Mode::ChildDies || mode == Mode::Disconnect;
    if (ok) {
        assert(n == 1 && response == 'R');
        assert(close(lock) == 0);
        assert(take(root, 0, 32, false) == Taken::kHeld);
        if (mode == Mode::ChildDies) assert(kill(pid, SIGKILL) == 0);
        if (mode == Mode::Normal) assert(write(pipe[0], "Q", 1) == 1);
    } else {
        assert(n == 0);
    }
    close(pipe[0]);
    int status;
    assert(waitpid(pid, &status, 0) == pid);
    if (mode == Mode::ChildDies) assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
    else {
        int expected = mode == Mode::Normal ? 0 : mode == Mode::Disconnect ? 4 : mode == Mode::NoExe ? 42 : 3;
        assert(WIFEXITED(status) && WEXITSTATUS(status) == expected);
    }
    if (!ok && mode != Mode::NotLocked) {
        assert(take(root, 0, 32, false) == Taken::kHeld);
        assert(close(lock) == 0);
    }
    assert(close(acquire(root)) == 0);
}

int main() {
    alarm(25);
    char folder[] = "blank-XXXXXX";
    assert(mkdtemp(folder));
    char* root = realpath(folder, nullptr);
    assert(root);
    for (Mode m : {Mode::Normal, Mode::ChildDies, Mode::Disconnect, Mode::WrongFile,
                   Mode::NotLocked, Mode::SeparateOpen, Mode::NoExe}) run(root, m);
    assert(rmdir(root) == 0);
    assert(unlink((std::string(root)+".in-use").c_str()) == 0);
    assert(unlink((std::string(root)+".in-use.turn").c_str()) == 0);
    free(root);
    puts("Tianmen -> ikernel: 7 cases OK");
}
