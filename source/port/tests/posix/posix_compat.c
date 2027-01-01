/*
 * posix_compat.c - the implementations behind posix_compat.h (the Microsoft C run-time names over POSIX for the
 * macOS test programs; unit MAC0).  Compiled without posix_compat.h's macros in force, so that the POSIX calls
 * here are the real ones.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/clonefile.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* <sys/stat.h>'s st_mtime macro would rename posix_compat.h's member: this file names st_mtimespec itself */
#undef st_mtime
#include "posix_compat.h"
#undef fopen
#undef remove
#undef rename

/* a Windows path in the test programs' form, with '/' separators (truncated to PATH_MAX) */
static const char *pc_path(const char *in, char out[PATH_MAX])
{
    size_t i;
    if (in == NULL) {
        return NULL;
    }
    for (i = 0; in[i] != '\0' && i + 1u < PATH_MAX; i++) {
        out[i] = in[i] == '\\' ? '/' : in[i];
    }
    out[i] = '\0';
    return out;
}

int pc_open(const char *path, int flags, int mode)
{
    char p[PATH_MAX];
    int f = 0;
    mode_t m = 0;
    switch (flags & 3) {
    case _O_WRONLY: f = O_WRONLY; break;
    case _O_RDWR: f = O_RDWR; break;
    default: f = O_RDONLY; break;
    }
    f |= (flags & _O_APPEND) ? O_APPEND : 0;
    f |= (flags & _O_CREAT) ? O_CREAT : 0;
    f |= (flags & _O_TRUNC) ? O_TRUNC : 0;
    f |= (flags & _O_EXCL) ? O_EXCL : 0;
    m |= (mode & _S_IREAD) ? (S_IRUSR | S_IRGRP | S_IROTH) : 0;
    m |= (mode & _S_IWRITE) ? S_IWUSR : 0;
    return open(pc_path(path, p), f, m);
}

int _read(int fd, void *buf, unsigned n)
{
    return (int)read(fd, buf, (size_t)n);
}

int _write(int fd, const void *buf, unsigned n)
{
    return (int)write(fd, buf, (size_t)n);
}

int _close(int fd)
{
    return close(fd);
}

long _lseek(int fd, long off, int whence)
{
    return (long)lseek(fd, (off_t)off, whence);
}

long _filelength(int fd)
{
    struct stat st;
    return fstat(fd, &st) == 0 ? (long)st.st_size : -1L;
}

int _chsize_s(int fd, long long n)
{
    return ftruncate(fd, (off_t)n) == 0 ? 0 : errno;
}

int pc_access(const char *path, int mode)
{
    char p[PATH_MAX];
    return access(pc_path(path, p), mode);
}

int pc_unlink(const char *path)
{
    char p[PATH_MAX];
    return unlink(pc_path(path, p));
}

int pc_chmod(const char *path, int mode)
{
    char p[PATH_MAX];
    return chmod(pc_path(path, p), (mode & _S_IWRITE) ? 0644 : 0444);
}

static int stat_common(const char *path, unsigned short *mode, long long *size, long long *mtime, long *nsec)
{
    char p[PATH_MAX];
    struct stat st;
    if (stat(pc_path(path, p), &st) != 0) {
        return -1;
    }
    *mode = (unsigned short)((S_ISDIR(st.st_mode) ? _S_IFDIR : S_ISREG(st.st_mode) ? _S_IFREG : 0) |
                             ((st.st_mode & S_IRUSR) ? _S_IREAD : 0) | ((st.st_mode & S_IWUSR) ? _S_IWRITE : 0));
    *size = (long long)st.st_size;
    *mtime = (long long)st.st_mtimespec.tv_sec;
    *nsec = st.st_mtimespec.tv_nsec;
    return 0;
}

int pc_stat(const char *path, struct _stat *s)
{
    long ns = 0;
    if (stat_common(path, &s->st_mode, &s->st_size, &s->st_mtime, &ns) != 0) {
        return -1;
    }
    s->st_mtimespec.tv_sec = s->st_mtime;
    s->st_mtimespec.tv_nsec = ns;
    return 0;
}

int pc_stat64(const char *path, struct _stat64 *s)
{
    long ns = 0;
    if (stat_common(path, &s->st_mode, &s->st_size, &s->st_mtime, &ns) != 0) {
        return -1;
    }
    s->st_mtimespec.tv_sec = s->st_mtime;
    s->st_mtimespec.tv_nsec = ns;
    return 0;
}

int pc_mkdir(const char *path)
{
    char p[PATH_MAX];
    return mkdir(pc_path(path, p), 0777);
}

int pc_rmdir(const char *path)
{
    char p[PATH_MAX];
    return rmdir(pc_path(path, p));
}

char *pc_getcwd(char *buf, int n)
{
    return getcwd(buf, (size_t)n);
}

FILE *pc_fopen(const char *path, const char *mode)
{
    char p[PATH_MAX];
    return fopen(pc_path(path, p), mode);
}

int pc_remove(const char *path)
{
    char p[PATH_MAX];
    return remove(pc_path(path, p));
}

int pc_rename(const char *a, const char *b)
{
    char p[PATH_MAX], q[PATH_MAX];
    return rename(pc_path(a, p), pc_path(b, q));
}

char *pc_fullpath(char *out, const char *path, size_t n)
{
    char p[PATH_MAX], r[PATH_MAX], cwd[PATH_MAX];
    size_t len;
    pc_path(path, p);
    if (realpath(p, r) == NULL) {
        if (p[0] == '/') {
            snprintf(r, sizeof r, "%s", p);
        } else if (getcwd(cwd, sizeof cwd) != NULL) {
            snprintf(r, sizeof r, "%s/%s", cwd, p);
        } else {
            return NULL;
        }
    }
    len = strlen(r);
    if (out == NULL) {
        return strdup(r);
    }
    if (len + 1u > n) {
        return NULL;
    }
    memcpy(out, r, len + 1u);
    return out;
}

int _get_pgmptr(char **out)
{
    static char path[PATH_MAX];
    uint32_t n = (uint32_t)sizeof path;
    char real[PATH_MAX];
    size_t i;
    if (_NSGetExecutablePath(path, &n) != 0) {
        return EINVAL;
    }
    if (realpath(path, real) != NULL) {
        snprintf(path, sizeof path, "%s", real);
    }
    for (i = 0; path[i] != '\0'; i++) {
        if (path[i] == '/') {
            path[i] = '\\';
        }
    }
    *out = path;
    return 0;
}

int pc_clonefile(const char *src, const char *dst)
{
    char p[PATH_MAX], q[PATH_MAX];
    return clonefile(pc_path(src, p), pc_path(dst, q), CLONE_NOFOLLOW) == 0 ? 0 : -1;
}

int pc_stricmp(const char *a, const char *b)
{
    return strcasecmp(a, b);
}

int pc_strnicmp(const char *a, const char *b, size_t n)
{
    return strncasecmp(a, b, n);
}

char *pc_strdup(const char *s)
{
    return strdup(s);
}

/* ---- the directory listing ------------------------------------------------------------------------------------ */
typedef struct PcFind {
    char (*names)[260];
    int count, next;
    char dir[PATH_MAX];
} PcFind;

/* NTFS's order for ASCII names: compared as upper case ("." and ".." sort first) */
static int find_cmp(const void *a, const void *b)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (;; x++, y++) {
        unsigned cx = *x, cy = *y;
        if (cx >= 'a' && cx <= 'z') {
            cx -= 32u;
        }
        if (cy >= 'a' && cy <= 'z') {
            cy -= 32u;
        }
        if (cx != cy || cx == 0u) {
            return (int)cx - (int)cy;
        }
    }
}

static void find_fill(PcFind *f, struct _finddata_t *d)
{
    char p[PATH_MAX + 262];
    struct stat st;
    const char *nm = f->names[f->next++];
    memset(d, 0, sizeof *d);
    snprintf(d->name, sizeof d->name, "%s", nm);
    snprintf(p, sizeof p, "%s/%s", f->dir, nm);
    if (stat(p, &st) == 0) {
        d->attrib = S_ISDIR(st.st_mode) ? _A_SUBDIR : _A_ARCH;
        if ((st.st_mode & S_IWUSR) == 0) {
            d->attrib |= _A_RDONLY;
        }
        d->size = S_ISDIR(st.st_mode) ? 0ul : (unsigned long)st.st_size;
        d->time_create = d->time_access = d->time_write = (long long)st.st_mtimespec.tv_sec;
    }
}

intptr_t _findfirst(const char *spec, struct _finddata_t *d)
{
    char p[PATH_MAX];
    char *slash;
    const char *pat;
    DIR *dir;
    struct dirent *e;
    PcFind *f;
    int cap = 64;
    pc_path(spec, p);
    slash = strrchr(p, '/');
    if (slash != NULL) {
        *slash = '\0';
        pat = slash + 1;
    } else {
        pat = p;
    }
    /* Windows: "*.*" matches every name, also one without a dot */
    if (strcmp(pat, "*.*") == 0) {
        pat = "*";
    }
    f = (PcFind *)calloc(1, sizeof *f);
    if (f == NULL) {
        errno = ENOMEM;
        return -1;
    }
    snprintf(f->dir, sizeof f->dir, "%s", slash != NULL ? (p[0] != '\0' ? p : "/") : ".");
    dir = opendir(f->dir);
    if (dir == NULL) {
        free(f);
        errno = ENOENT;
        return -1;
    }
    f->names = (char (*)[260])calloc((size_t)cap, sizeof *f->names);
    while (f->names != NULL && (e = readdir(dir)) != NULL) {
        if (fnmatch(pat, e->d_name, FNM_CASEFOLD) != 0) {
            continue;
        }
        if (f->count == cap) {
            char (*more)[260] = (char (*)[260])realloc(f->names, (size_t)cap * 2u * sizeof *f->names);
            if (more == NULL) {
                break;
            }
            f->names = more;
            cap *= 2;
        }
        snprintf(f->names[f->count++], 260, "%s", e->d_name);
    }
    closedir(dir);
    if (f->names == NULL || f->count == 0) {
        free(f->names);
        free(f);
        errno = ENOENT;
        return -1;
    }
    qsort(f->names, (size_t)f->count, sizeof *f->names, find_cmp);
    find_fill(f, d);
    return (intptr_t)f;
}

int _findnext(intptr_t h, struct _finddata_t *d)
{
    PcFind *f = (PcFind *)h;
    if (f == NULL || f->next >= f->count) {
        errno = ENOENT;
        return -1;
    }
    find_fill(f, d);
    return 0;
}

int _findclose(intptr_t h)
{
    PcFind *f = (PcFind *)h;
    if (f == NULL) {
        return -1;
    }
    free(f->names);
    free(f);
    return 0;
}
