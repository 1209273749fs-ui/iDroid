// SPDX-License-Identifier: GPL-3.0-or-later
//
// clone-root SRC DST UID GID CONTEXT [THREADS]: a second copy of an iOS home directory for another
// app, run by hand as root while nothing uses SRC, which is only read.
//
// Kept: modes, times, every extended attribute but SELinux's (CONTEXT takes its place), hard links,
// symbolic links, holes, fifos. Sockets are made anew by whoever serves them and are left out. DST
// must not exist, so a run never mixes with an older one. Ends with what it counted; 0 only where
// nothing failed.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/xattr.h>
#include <unistd.h>

#define PIECE (4 << 20)
#define QUEUE 4096

static uid_t uid;
static gid_t gid;
static const char *context;
static atomic_ulong files, dirs, links, hard, other, skipped, failed;
static atomic_ullong bytes;

static void fail(const char *what, const char *path) {
    if (atomic_fetch_add(&failed, 1) < 20) fprintf(stderr, "%s: %s: %s\n", what, path, strerror(errno));
}

static void label(const char *path) {
    if (lsetxattr(path, "security.selinux", context, strlen(context) + 1, 0)) fail("label", path);
}

static void attributes(const char *from, const char *to) {
    char names[16384];
    ssize_t n = llistxattr(from, names, sizeof names);
    if (n < 0) { if (errno != ENOTSUP) fail("listxattr", from); return; }
    for (char *p = names; p < names + n; p += strlen(p) + 1) {
        if (!strcmp(p, "security.selinux")) continue;
        char small[4096], *value = small;
        ssize_t size = lgetxattr(from, p, small, sizeof small);
        if (size < 0 && errno == ERANGE) {
            size = lgetxattr(from, p, NULL, 0);
            value = size < 0 ? NULL : malloc((size_t)size + 1);
            if (value) size = lgetxattr(from, p, value, (size_t)size);
        }
        if (size < 0 || !value || lsetxattr(to, p, value, (size_t)size, 0)) fail(p, from);
        if (value != small) free(value);
    }
}

// Owner before mode: a change of owner clears the set-id bits. Times last.
static void dress(const char *from, const char *to, const struct stat *st) {
    if (lchown(to, uid, gid)) fail("chown", to);
    if (!S_ISLNK(st->st_mode) && chmod(to, st->st_mode & 07777)) fail("chmod", to);
    attributes(from, to);
    label(to);
    struct timespec t[2] = {st->st_atim, st->st_mtim};
    if (utimensat(AT_FDCWD, to, t, AT_SYMLINK_NOFOLLOW)) fail("times", to);
}

static int data(int in, int out, off_t size, char *buffer) {
    off_t at = 0;
    while (at < size) {
        off_t from = lseek(in, at, SEEK_DATA);
        if (from < 0) { if (errno == ENXIO) break; return -1; }
        off_t end = lseek(in, from, SEEK_HOLE);
        if (end < 0) return -1;
        if (end > size) end = size;
        for (at = from; at < end;) {
            ssize_t n = pread(in, buffer, end - at > PIECE ? PIECE : (size_t)(end - at), at);
            if (n <= 0) return -1;
            for (ssize_t done = 0; done < n;) {
                ssize_t w = pwrite(out, buffer + done, (size_t)(n - done), at + done);
                if (w <= 0) return -1;
                done += w;
            }
            at += n;
            atomic_fetch_add(&bytes, (unsigned long long)n);
        }
    }
    return ftruncate(out, size);
}

static void copy(const char *from, const char *to, char *buffer) {
    struct stat st;
    int in = open(from, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (in < 0) { fail("open", from); return; }
    int out = open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (out < 0) { fail("create", to); close(in); return; }
    if (fstat(in, &st) || data(in, out, st.st_size, buffer)) fail("copy", from);
    close(in);
    if (close(out)) fail("close", to);
    dress(from, to, &st);
    atomic_fetch_add(&files, 1);
}

static struct { char *from, *to; } queue[QUEUE];
static unsigned head, tail;
static int over;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER, room = PTHREAD_COND_INITIALIZER;

static void *work(void *unused) {
    (void)unused;
    char *buffer = malloc(PIECE);
    if (!buffer) { fail("memory", ""); exit(1); }
    for (;;) {
        pthread_mutex_lock(&lock);
        while (head == tail && !over) pthread_cond_wait(&more, &lock);
        if (head == tail) { pthread_mutex_unlock(&lock); break; }
        char *from = queue[head % QUEUE].from, *to = queue[head % QUEUE].to;
        head++;
        pthread_cond_signal(&room);
        pthread_mutex_unlock(&lock);
        copy(from, to, buffer);
        free(from);
        free(to);
    }
    free(buffer);
    return NULL;
}

static char *join(const char *dir, const char *name) {
    char *path = NULL;
    if (asprintf(&path, "%s/%s", dir, name) < 0) { fail("memory", dir); exit(1); }
    return path;
}

// What must wait for every file: the other names of one, and a directory's own times.
struct later { char *from, *to; struct stat st; struct later *next; };
static struct later *directories, *names;
static struct first { dev_t dev; ino_t ino; char *to; struct first *next; } *firsts[65536];

static void keep(struct later **list, char *from, char *to, const struct stat *st) {
    struct later *l = malloc(sizeof *l);
    if (!l) { fail("memory", from); exit(1); }
    l->from = from; l->to = to; l->st = *st; l->next = *list;
    *list = l;
}

static void walk(char *from, char *to, const struct stat *self) {
    if (mkdir(to, 0700)) { fail("mkdir", to); return; }
    atomic_fetch_add(&dirs, 1);
    DIR *d = opendir(from);
    if (!d) { fail("opendir", from); return; }
    for (;;) {
        errno = 0;
        struct dirent *e = readdir(d);
        if (!e) { if (errno) fail("readdir", from); break; }
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *a = join(from, e->d_name), *b = join(to, e->d_name);
        struct stat st;
        if (lstat(a, &st)) { fail("stat", a); free(a); free(b); continue; }
        if (S_ISDIR(st.st_mode)) { walk(a, b, &st); continue; }  // it keeps the two names
        if (S_ISREG(st.st_mode)) {
            if (st.st_nlink > 1) {
                struct first **slot = &firsts[(st.st_ino * 2654435761u >> 16) & 65535], *f = *slot;
                while (f && (f->ino != st.st_ino || f->dev != st.st_dev)) f = f->next;
                if (f) { free(a); keep(&names, f->to, b, &st); continue; }
                f = malloc(sizeof *f);
                if (!f || !(f->to = strdup(b))) { fail("memory", a); exit(1); }
                f->dev = st.st_dev; f->ino = st.st_ino; f->next = *slot;
                *slot = f;
            }
            pthread_mutex_lock(&lock);
            while (tail - head == QUEUE) pthread_cond_wait(&room, &lock);
            queue[tail % QUEUE].from = a; queue[tail % QUEUE].to = b;
            tail++;
            pthread_cond_signal(&more);
            pthread_mutex_unlock(&lock);
            continue;
        }
        if (S_ISLNK(st.st_mode)) {
            char target[4097];
            ssize_t n = readlink(a, target, sizeof target - 1);
            if (n < 0) fail("readlink", a);
            else {
                target[n] = 0;
                if (symlink(target, b)) fail("symlink", b);
                else { dress(a, b, &st); atomic_fetch_add(&links, 1); }
            }
        } else if (S_ISFIFO(st.st_mode)) {
            if (mkfifo(b, 0600)) fail("mkfifo", b);
            else { dress(a, b, &st); atomic_fetch_add(&other, 1); }
        } else atomic_fetch_add(&skipped, 1);
        free(a);
        free(b);
    }
    closedir(d);
    keep(&directories, from, to, self);
}

static void *tell(void *unused) {
    (void)unused;
    for (;;) {
        sleep(5);
        fprintf(stderr, "… %lu files, %llu MiB, %lu failed\n", files, bytes >> 20, failed);
    }
}

int main(int argc, char **argv) {
    struct stat st, there;
    if (argc < 6) { fprintf(stderr, "clone-root SRC DST UID GID CONTEXT [THREADS]\n"); return 2; }
    uid = (uid_t)strtoul(argv[3], NULL, 10);
    gid = (gid_t)strtoul(argv[4], NULL, 10);
    context = argv[5];
    int threads = argc > 6 ? atoi(argv[6]) : 4;
    if (uid < 10000 || threads < 1 || threads > 16 || lstat(argv[1], &st) || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "bad source, owner or thread count\n");
        return 2;
    }
    if (!lstat(argv[2], &there)) { fprintf(stderr, "%s is there already\n", argv[2]); return 2; }
    umask(077);
    pthread_t workers[16], teller;
    for (int i = 0; i < threads; i++)
        if (pthread_create(&workers[i], NULL, work, NULL)) { fail("thread", ""); return 1; }
    pthread_create(&teller, NULL, tell, NULL);
    walk(strdup(argv[1]), strdup(argv[2]), &st);
    pthread_mutex_lock(&lock);
    over = 1;
    pthread_cond_broadcast(&more);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < threads; i++) pthread_join(workers[i], NULL);
    for (struct later *l = names; l; l = l->next) {
        if (link(l->from, l->to)) fail("link", l->to);
        else atomic_fetch_add(&hard, 1);
    }
    for (struct later *l = directories; l; l = l->next) dress(l->from, l->to, &l->st);
    sync();
    printf("files %lu dirs %lu links %lu hard %lu fifos %lu sockets %lu MiB %llu failed %lu\n",
           files, dirs, links, hard, other, skipped, bytes >> 20, failed);
    return failed ? 1 : 0;
}
