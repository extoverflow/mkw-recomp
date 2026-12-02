// PS5 implementation of platform.h, files and the file system: linux_fs.c (8cbbfe1) on the payload SDK's FreeBSD libc.
// The differences (no renameat2; the temporary directory under /data) and the code map: kept outside
// this repo.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "platform.h"
#include "ps5_int.h"

// ---- files

int plat_file_exists(const char *path) {
    struct stat st;
    return !stat(path, &st) && !S_ISDIR(st.st_mode);
}

int plat_dir_exists(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

int plat_full_path(const char *path, char *out, size_t cap) {
    if (path[0] == '/') return snprintf(out, cap, "%s", path) < (int)cap;
    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof cwd)) return 0;
    return snprintf(out, cap, "%s/%s", cwd, path) < (int)cap;
}

void plat_file_mkdir_p(const char *path) {
    char tmp[PATH_MAX];
    if (snprintf(tmp, sizeof tmp, "%s", path) >= (int)sizeof tmp) return;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char c = *p;
            *p = 0;
            mkdir(tmp, 0755);
            *p = c;
        }
    }
    mkdir(tmp, 0755);
}

// Bytes the runtime's file layer wrote (the title's storage write budget: ps5_main.c memory_report).
uint64_t ps5_fs_bytes_written;

static int write_all(int fd, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n) {
        ssize_t k = write(fd, p, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return 0;
        __atomic_add_fetch(&ps5_fs_bytes_written, (uint64_t)k, __ATOMIC_RELAXED);
        p += k, n -= (size_t)k;
    }
    return 1;
}

uint8_t *plat_file_read(const char *path, uint64_t *size) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    uint8_t *buf = NULL;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size < (1ll << 30)) {
        buf = malloc((size_t)st.st_size + 1);
        size_t got = 0;
        while (buf && got < (size_t)st.st_size) {
            ssize_t k = read(fd, buf + got, (size_t)st.st_size - got);
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) break;
            got += (size_t)k;
        }
        if (buf && got != (size_t)st.st_size) {
            free(buf);
            buf = NULL;
        }
        if (buf) {
            buf[st.st_size] = 0;
            *size = (uint64_t)st.st_size;
        }
    }
    close(fd);
    return buf;
}

int plat_file_write(const char *path, const void *data, size_t n) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return 0;
    int ok = write_all(fd, data, n);
    return close(fd) == 0 && ok;
}

// O_APPEND makes each write land whole at the end of the file, from any thread.
PlatAppend *plat_append_open(const char *path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
    return fd < 0 ? NULL : (PlatAppend *)(intptr_t)(fd + 1);
}

int plat_append_write(PlatAppend *f, const void *data, size_t n) {
    int fd = (int)(intptr_t)f - 1;
    ssize_t k;
    do k = write(fd, data, n);
    while (k < 0 && errno == EINTR);
    if (k > 0) __atomic_add_fetch(&ps5_fs_bytes_written, (uint64_t)k, __ATOMIC_RELAXED);
    return k == (ssize_t)n;
}

// Flushes the directory holding path, so a rename into it survives a crash.
static void sync_dir_of(const char *path) {
    char dir[PATH_MAX];
    if (snprintf(dir, sizeof dir, "%s", path) >= (int)sizeof dir) return;
    char *slash = strrchr(dir, '/');
    if (slash == dir) slash[1] = 0;
    else if (slash) *slash = 0;
    else strcpy(dir, ".");
    int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
}

int plat_file_replace(const char *from, const char *to) {
    if (rename(from, to)) return 0;
    sync_dir_of(to);
    return 1;
}

int plat_file_write_atomic(const char *path, const void *data, size_t n) {
    char tmp[PATH_MAX + 48];
    int len = snprintf(tmp, sizeof tmp, "%s.%u.%u.tmp", path, plat_process_id(), plat_thread_id());
    if (len < 0 || len >= (int)sizeof tmp) return 0;
    // A read-only file stays as it is, as on Windows: rename() alone would replace it (a mkw.ini set read-only).
    // Read-only is the owner's write bit (plat_file_set_readonly). Not access(W_OK) as on Linux: it checks the real
    // uid, which is 1 in a PS5 process whose effective uid is 0, and refuses every root-owned file (fs_diag, 12/11/2026).
    struct stat st;
    if (!stat(path, &st) && !(st.st_mode & S_IWUSR)) return 0;
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return 0;
    int ok = write_all(fd, data, n) && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (ok && !rename(tmp, path)) {
        sync_dir_of(path);
        return 1;
    }
    unlink(tmp);
    return 0;
}

int plat_file_sync(FILE *f) { return !fflush(f) && !fsync(fileno(f)); }

void plat_file_delete(const char *path) { unlink(path); }

// linux_fs.c:180 (upstream 3042c59): the modification time in ns, 0 when missing; FreeBSD's stat has st_mtim too.
uint64_t plat_path_write_time(const char *path) {
    struct stat st;
    return stat(path, &st) ? 0 : (uint64_t)st.st_mtim.tv_sec * 1000000000u + (uint64_t)st.st_mtim.tv_nsec;
}

int64_t plat_file_size(const char *path) {
    struct stat st;
    return stat(path, &st) ? -1 : (int64_t)st.st_size;
}

// The owner's write permission stands for Windows' read-only attribute.
int plat_file_set_readonly(const char *path, int on) {
    struct stat st;
    if (stat(path, &st)) return 0;
    mode_t m = on ? st.st_mode & ~(mode_t)0222 : st.st_mode | S_IWUSR;
    return chmod(path, m & 07777) == 0;
}

int plat_file_lock(const char *path) {
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) return -1;
    if (!flock(fd, LOCK_EX | LOCK_NB)) return 1;   // fd stays open: the lock lives as long as the process
    int e = errno;
    close(fd);
    return e == EWOULDBLOCK ? 0 : -1;
}

int plat_file_list(const char *dir, const char *ext, int (*cb)(const char *name, void *ctx), void *ctx) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    size_t el = strlen(ext);
    for (struct dirent *e; (e = readdir(d));) {
        size_t n = strlen(e->d_name);
        if (n < el || strcmp(e->d_name + n - el, ext) || e->d_name[0] == '.') continue;
        if (!cb(e->d_name, ctx)) break;
    }
    closedir(d);
    return 1;
}

// A PlatFile is the descriptor + 1, so descriptor 0 is not NULL.
PlatFile *plat_file_open(const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

PlatFile *plat_file_open_unbuffered(const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_DIRECT);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

static int fd_of(PlatFile *f) { return (int)(intptr_t)f - 1; }

void plat_file_close(PlatFile *f) {
    if (f) close(fd_of(f));
}

// The kernel's write into the buffer does not fault into ps5_mem.c: the pages are made ready first, and where a
// stricter 4 KiB neighbour keeps the kernel page closed (EFAULT) while the guest may write the buffer itself, the
// bytes go through a bounce buffer and a copy, which faults like any write of the guest (hooks, write watch). A buffer
// the guest may not write still gets -2, as linux_fs.c's EFAULT does.
int64_t plat_file_pread(PlatFile *f, void *buf, uint32_t n, uint64_t off) {
    ssize_t k;
    uint64_t a = (uint64_t)(uintptr_t)buf;
    ps5_mem_prepare_write(a, n);
    do k = pread(fd_of(f), buf, n, (off_t)off);
    while (k < 0 && errno == EINTR);
    if (k >= 0 || errno != EFAULT) return k >= 0 ? k : -1;
    static int told;
    char why[160];
    if (!ps5_mem_writable(a, n, why, sizeof why)) return -2;
    if (!told++) fprintf(stderr, "[host] fs: ps5: pread of %u bytes into %p through a bounce buffer (%s)\n", n, buf, why);
    void *tmp = malloc(n ? n : 1);
    if (!tmp) return -1;
    do k = pread(fd_of(f), tmp, n, (off_t)off);
    while (k < 0 && errno == EINTR);
    if (k > 0) memcpy(buf, tmp, (size_t)k);
    free(tmp);
    return k >= 0 ? k : -1;
}

// platform.h's plat_file_fs_free (upstream 2026-11-30, memory_spill.c): the volume's free bytes for an unprivileged
// writer, as linux_fs.c's fstatvfs; -1 when the call fails. The console's /data and the USB drive are FreeBSD file
// systems and answer statvfs.
int64_t plat_file_fs_free(PlatFile *f) {
    struct statvfs v;
    return fstatvfs(fd_of(f), &v) ? -1 : (int64_t)v.f_bavail * (int64_t)v.f_frsize;
}

int plat_file_id(PlatFile *f, PlatFileId *out) {
    struct stat st;
    if (fstat(fd_of(f), &st)) return 0;
    *out = (PlatFileId){(uint64_t)st.st_dev, (uint64_t)st.st_ino, (uint64_t)st.st_size,
                        (uint64_t)st.st_mtim.tv_sec * 1000000000u + (uint64_t)st.st_mtim.tv_nsec,
                        (uint64_t)st.st_ctim.tv_sec * 1000000000u + (uint64_t)st.st_ctim.tv_nsec};
    return 1;
}

const void *plat_file_map(PlatFile *f) {
    struct stat st;
    if (fstat(fd_of(f), &st) || !st.st_size) return NULL;
    void *v = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_SHARED, fd_of(f), 0);
    return v == MAP_FAILED ? NULL : v;
}

int plat_fs_os_error(void) { return errno; }

static int fs_err(int e) {
    switch (e) {
    case ENOENT: case ENOTDIR: return PLAT_FS_NOT_FOUND;
    case EEXIST: return PLAT_FS_EXISTS;
    case ENOTEMPTY: return PLAT_FS_NOT_EMPTY;
    case EBUSY: case ETXTBSY: return PLAT_FS_BUSY;
    default: return PLAT_FS_ERROR;
    }
}

// lstat, as linux_fs.c uses it. A title may not lstat or fstatat (EPERM, 13/11/2026: stat and open+fstat work), and
// in a title nothing can make a symlink (Gate 0: link and symlink fail on /data), so there stat answers the same.
static int nofollow_stat(const char *path, struct stat *st) {
    if (!lstat(path, st)) return 0;
    return errno == EPERM ? stat(path, st) : -1;
}

int plat_fs_kind(const char *path) {
    struct stat st;
    if (nofollow_stat(path, &st)) return PLAT_FS_MISSING;
    return S_ISLNK(st.st_mode) ? PLAT_FS_LINK : S_ISDIR(st.st_mode) ? PLAT_FS_DIR : PLAT_FS_FILE;
}

int plat_fs_mkdir(const char *path) { return mkdir(path, 0755) ? fs_err(errno) : PLAT_FS_OK; }

// Deleting needs write access to the directory, not to the entry. A read-only directory (a save folder copied from
// elsewhere, a read-only directory as Windows' plat_fs_rmdir clears) gets its owner's write bit back once and the
// removal is retried.
static int remove_entry(const char *path, int dir) {
    if (!(dir ? rmdir(path) : unlink(path))) return PLAT_FS_OK;
    int e = errno;
    char parent[PATH_MAX];
    const char *slash = strrchr(path, '/');
    struct stat st;
    if ((e != EACCES && e != EPERM) || !slash || (size_t)(slash - path) >= sizeof parent) return fs_err(e);
    snprintf(parent, sizeof parent, "%.*s", (int)(slash - path), path);
    if (!*parent || stat(parent, &st) || (st.st_mode & S_IWUSR) || chmod(parent, (st.st_mode & 07777) | S_IWUSR))
        return fs_err(e);
    return (dir ? rmdir(path) : unlink(path)) ? fs_err(errno) : PLAT_FS_OK;
}

int plat_fs_rmdir(const char *path) {
    struct stat st;
    if (!nofollow_stat(path, &st) && S_ISLNK(st.st_mode)) return remove_entry(path, 0);
    return remove_entry(path, 1);
}

int plat_fs_unlink(const char *path) { return remove_entry(path, 0); }

// Windows' rule that a rename never replaces: FreeBSD has no renameat2(RENAME_NOREPLACE), so this is linux_fs.c's
// fallback, a check first, which another process could race but the save directories are ours.
int plat_fs_rename(const char *from, const char *to, int durable) {
    if (plat_fs_kind(to) != PLAT_FS_MISSING) return PLAT_FS_EXISTS;
    if (rename(from, to)) return fs_err(errno);
    if (durable) {
        sync_dir_of(from);
        sync_dir_of(to);
    }
    return PLAT_FS_OK;
}

int plat_fs_link(const char *existing, const char *path) { return link(existing, path) ? fs_err(errno) : PLAT_FS_OK; }

int plat_fs_links(const char *path) {
    struct stat st;
    return stat(path, &st) ? 0 : (int)st.st_nlink;
}

void plat_fs_sync_dir(const char *path) {
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
}

// Open files never stop a rename here.
void plat_fs_busy_reason(const char *dir, char *out, size_t cap) {
    (void)dir;
    if (cap) *out = 0;
}

int plat_fs_list(const char *dir, int (*cb)(const char *name, int kind, uint64_t size, void *ctx), void *ctx) {
    DIR *d = opendir(dir);
    if (!d) return fs_err(errno);
    // linux_fs.c fstatats each entry; a title may not (nofollow_stat): the kind comes from d_type where the file
    // system gives it, the size of a file from a stat of its path.
    char path[PATH_MAX];
    size_t len = strlen(dir);
    if (len + 2 >= sizeof path) {
        closedir(d);
        return PLAT_FS_ERROR;
    }
    memcpy(path, dir, len);
    path[len++] = '/';
    for (struct dirent *e; (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        size_t n = strlen(e->d_name);
        if (len + n >= sizeof path) continue;
        memcpy(path + len, e->d_name, n + 1);
        int kind = e->d_type == DT_LNK ? PLAT_FS_LINK : e->d_type == DT_DIR ? PLAT_FS_DIR : PLAT_FS_FILE;
        struct stat st;
        if (e->d_type == DT_UNKNOWN || kind == PLAT_FS_FILE) {
            if (nofollow_stat(path, &st)) continue;
            kind = S_ISLNK(st.st_mode) ? PLAT_FS_LINK : S_ISDIR(st.st_mode) ? PLAT_FS_DIR : PLAT_FS_FILE;
        }
        if (!cb(e->d_name, kind, kind == PLAT_FS_FILE ? (uint64_t)st.st_size : 0, ctx)) break;
    }
    closedir(d);
    return PLAT_FS_OK;
}

PlatFile *plat_fs_open(const char *path, int write, int *err) {
    struct stat st;
    int fd = open(path, (write ? O_RDWR : O_RDONLY) | O_CLOEXEC);
    if (fd >= 0 && (fstat(fd, &st) || !S_ISREG(st.st_mode))) {
        close(fd);
        fd = -1, errno = ENOENT;
    }
    if (fd < 0 && err) *err = fs_err(errno);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

PlatFile *plat_fs_create(const char *path, int *err) {
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0 && err) *err = fs_err(errno);
    return fd < 0 ? NULL : (PlatFile *)(intptr_t)(fd + 1);
}

int64_t plat_file_pwrite(PlatFile *f, const void *buf, uint32_t n, uint64_t off) {
    ssize_t k;
    do k = pwrite(fd_of(f), buf, n, (off_t)off);
    while (k < 0 && errno == EINTR);
    if (k > 0) __atomic_add_fetch(&ps5_fs_bytes_written, (uint64_t)k, __ATOMIC_RELAXED);
    return k;
}

int plat_file_set_size(PlatFile *f, uint64_t size) { return ftruncate(fd_of(f), (off_t)size) ? fs_err(errno) : 0; }

int plat_file_fsync(PlatFile *f) { return fsync(fd_of(f)) == 0; }

// A title cannot write /tmp: TMPDIR, else a folder of ours under /data, made on first use.
#define PS5_TEMP_DIR PS5_DATA_DIR "/tmp"

int plat_temp_dir(char *out, size_t cap) {
    const char *t = getenv("TMPDIR");
    if (!t || !*t) {
        t = PS5_TEMP_DIR;
        plat_file_mkdir_p(t);
    }
    size_t n = strlen(t);
    while (n > 1 && t[n - 1] == '/') n--;
    return snprintf(out, cap, "%.*s", (int)n, t) < (int)cap;
}

void plat_append_close(PlatAppend *f) {
    if (f) close((int)(intptr_t)f - 1);
}
