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
