// SPDX-License-Identifier: GPL-3.0-or-later
#include <android/native_window_jni.h>
#include <fcntl.h>
#include <jni.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

// Only the app-private empty lab root. Never open a caller-supplied data path
// from an intent. This lock is not an ikernel handoff or a guest root lock.
JNIEXPORT jint JNICALL Java_dev_tianmen_duo_lab_Gate_claim(JNIEnv *env, jclass cls, jstring root) {
    (void)cls;
    const char *path = (*env)->GetStringUTFChars(env, root, NULL);
    if (!path) return -1;
    int fd = open(path, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    (*env)->ReleaseStringUTFChars(env, root, path);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) || st.st_uid != getuid() || (st.st_mode & 0007) ||
        flock(fd, LOCK_EX | LOCK_NB)) {
        close(fd);
        return -1;
    }
    return fd;
}

JNIEXPORT void JNICALL Java_dev_tianmen_duo_lab_Gate_release(JNIEnv *env, jclass cls, jint fd) {
    (void)env; (void)cls;
    if (fd >= 0) close(fd);
}

JNIEXPORT jlong JNICALL Java_dev_tianmen_duo_lab_Gate_extent(JNIEnv *env, jclass cls, jobject surface) {
    (void)cls;
    ANativeWindow *w = ANativeWindow_fromSurface(env, surface);
    if (!w) return 0;
    int width = ANativeWindow_getWidth(w), height = ANativeWindow_getHeight(w);
    ANativeWindow_release(w);
    return width > 0 && height > 0 ? ((jlong)width << 32) | height : 0;
}
