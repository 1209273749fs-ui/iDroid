// SPDX-License-Identifier: GPL-3.0-or-later
#include <android/native_window_jni.h>
#include <fcntl.h>
#include <jni.h>
#include "../kernel/one_system.h"
#include <sys/stat.h>
#include <unistd.h>

// Only the app-private empty lab root. Never open a caller-supplied data path
// from an intent. This lock is not an ikernel handoff or a guest root lock.
extern "C" JNIEXPORT jint JNICALL Java_dev_tianmen_duo_lab_Gate_claim(JNIEnv *env, jclass cls, jstring root) {
    (void)cls;
    const char *path = env->GetStringUTFChars(root, nullptr);
    if (!path) return -1;
    int fd = open(path, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    env->ReleaseStringUTFChars(root, path);
    if (fd < 0) return -1;
    // Pin the directory while selecting the same sibling lock as ikernel.
    // Never replace a held lock, and reject even kNoLock in the lab.
    const auto canonical = idroid::one_system::detail::link_of(
        "/proc/self/fd/" + std::to_string(fd));
    struct stat st{}, check{};
    int lock = -1;
    if (!canonical.empty() && canonical.front() == '/' && !fstat(fd, &st) &&
        st.st_uid == getuid() && !(st.st_mode & 0007) &&
        !lstat(canonical.c_str(), &check) && check.st_dev == st.st_dev && check.st_ino == st.st_ino &&
        idroid::one_system::take(canonical.c_str(), 0, 32, false, &lock) ==
            idroid::one_system::Taken::kYes) {
        if (lstat(canonical.c_str(), &check) || check.st_dev != st.st_dev || check.st_ino != st.st_ino) {
            close(lock);
            lock = -1;
        }
    }
    close(fd);
    return lock;
}

extern "C" JNIEXPORT void JNICALL Java_dev_tianmen_duo_lab_Gate_release(JNIEnv *env, jclass cls, jint fd) {
    (void)env; (void)cls;
    if (fd >= 0) close(fd);
}

extern "C" JNIEXPORT jlong JNICALL Java_dev_tianmen_duo_lab_Gate_extent(JNIEnv *env, jclass cls, jobject surface) {
    (void)cls;
    ANativeWindow *w = ANativeWindow_fromSurface(env, surface);
    if (!w) return 0;
    int width = ANativeWindow_getWidth(w), height = ANativeWindow_getHeight(w);
    ANativeWindow_release(w);
    return width > 0 && height > 0 ? ((jlong)width << 32) | height : 0;
}

#ifdef TIANMEN_LAB
#include <spawn.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>

// Isolated check only. The Gate activity exposes no intent for executable
// paths. Run from a worker, with an empty private root, never on the UI thread.
static bool check_child(int lock, const char* root, const char* exe) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair)) return false;
    int channel = fcntl(pair[1], F_DUPFD_CLOEXEC, 4);
    close(pair[1]);
    if (channel < 0) { close(pair[0]); return false; }
    char* args[] = {const_cast<char*>(exe), const_cast<char*>("--tianmen-check"),
                    const_cast<char*>(root), nullptr};
    char* env[] = {nullptr};
    pid_t child = -1;
    posix_spawn_file_actions_t actions;
    if (!posix_spawn_file_actions_init(&actions)) {
        if (!posix_spawn_file_actions_adddup2(&actions, channel, STDIN_FILENO) &&
            !posix_spawn_file_actions_adddup2(&actions, channel, STDOUT_FILENO) &&
            !posix_spawn_file_actions_adddup2(&actions, lock, 3)) {
            if (posix_spawn(&child, exe, &actions, nullptr, args, env)) child = -1;
        }
        posix_spawn_file_actions_destroy(&actions);
    }
    close(channel);
    if (child <= 0) { close(pair[0]); return false; }
    pollfd p{pair[0], POLLIN, 0};
    char reply;
    bool ready = poll(&p, 1, 4000) == 1 && recv(pair[0], &reply, 1, 0) == 1 && reply == 'R';
    if (ready) ready = send(pair[0], "Q", 1, MSG_NOSIGNAL) == 1;
    close(pair[0]);
    int status = 0;
    for (int i = 0; i < 200; ++i) {
        pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child) return ready && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (done < 0 && errno != EINTR) return false;
        usleep(10000);
    }
    kill(child, SIGKILL);
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    return false;
}

extern "C" JNIEXPORT jboolean JNICALL Java_dev_tianmen_duo_lab_Gate_checkKernel(
        JNIEnv* env, jclass, jint lock, jstring directory, jstring binary) {
    if (lock < 32 || !directory || !binary) return JNI_FALSE;
    const char* root = env->GetStringUTFChars(directory, nullptr);
    if (!root) return JNI_FALSE;
    const char* exe = env->GetStringUTFChars(binary, nullptr);
    const bool ok = exe && exe[0] == '/' && check_child(lock, root, exe);
    if (exe) env->ReleaseStringUTFChars(binary, exe);
    env->ReleaseStringUTFChars(directory, root);
    return ok ? JNI_TRUE : JNI_FALSE;
}
#else
extern "C" JNIEXPORT jboolean JNICALL Java_dev_tianmen_duo_lab_Gate_checkKernel(
        JNIEnv*, jclass, jint, jstring, jstring) {
    return JNI_FALSE;
}
#endif
