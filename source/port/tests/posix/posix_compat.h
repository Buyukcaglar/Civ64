/*
 * posix_compat.h - the Microsoft C run-time names that the headless test programs use (the tests/test_
 * programs and tests/headless), over POSIX, for the macOS build (unit MAC0, docs/verify/BRIEF-mac.md).
 *
 * Only build-mac.sh uses this folder: it force-includes this header (-include) into the test programs and
 * the harness, puts tests/posix first on their include path (so that <io.h> and <direct.h> resolve to the
 * one-line headers beside this one) and links posix_compat.c into them.  The portable layers (core, rt,
 * platform/w16, present, res) never see it, and the Windows build never reads this folder.
 *
 * This header includes only <stddef.h>, <stdint.h>, <stdio.h>, <stdlib.h> and <string.h>, which the test
 * programs include anyway: some of them define names that POSIX headers declare (the emulated DOS's O_RDONLY,
 * a test's own sync() or tzname()), so <fcntl.h>, <unistd.h>, <time.h> and the others stay in
 * posix_compat.c.  The constants below are Microsoft's values; posix_compat.c translates them.
 *
 * Paths: the test programs build paths with '\' as the Windows separator.  Every wrapper that takes a path
 * turns each '\' into '/' first (no real file name of a run contains a backslash).  Directory listings
 * (_findfirst/_findnext) return the entries in the order NTFS returns them on Windows (by name, ASCII letters
 * compared as upper case, "." and ".." first), so that a listing does not depend on APFS's order.
 */
#ifndef CIV_POSIX_COMPAT_H
#define CIV_POSIX_COMPAT_H

#ifndef _WIN32

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- <io.h> and <fcntl.h>: low-level files (Microsoft's flag values) ------------------------------------ */
#define _O_RDONLY 0x0000
#define _O_WRONLY 0x0001
#define _O_RDWR 0x0002
#define _O_APPEND 0x0008
#define _O_CREAT 0x0100
#define _O_TRUNC 0x0200
#define _O_EXCL 0x0400
#define _O_TEXT 0x4000
#define _O_BINARY 0x8000
#define _S_IFMT 0xF000
#define _S_IFDIR 0x4000
#define _S_IFREG 0x8000
#define _S_IREAD 0x0100
#define _S_IWRITE 0x0080

int pc_open(const char *path, int flags, int mode);
#define _open(...) pc_open_sel_(__VA_ARGS__, 0, 0)
#define pc_open_sel_(path, flags, mode, ...) pc_open((path), (flags), (mode))
int _read(int fd, void *buf, unsigned n);
int _write(int fd, const void *buf, unsigned n);
int _close(int fd);
long _lseek(int fd, long off, int whence);
long _filelength(int fd);
int _chsize_s(int fd, long long n);
int pc_access(const char *path, int mode);
#define _access(path, mode) pc_access((path), (mode))
int pc_unlink(const char *path);
#define _unlink(path) pc_unlink(path)
int pc_chmod(const char *path, int mode);          /* only the read-only bit means anything on Windows */
#define _chmod(path, mode) pc_chmod((path), (mode))

/* ---- <sys/stat.h>: _stat and _stat64 with the fields the tests read.  st_mtime is both a member and, once a
   source includes <sys/stat.h>, that header's macro for st_mtimespec.tv_sec: both are filled ---------------- */
#pragma push_macro("st_mtime")
#undef st_mtime
struct pc_timespec_ {
    long long tv_sec;
    long tv_nsec;
};
struct _stat {
    unsigned short st_mode;
    long long st_size;
    long long st_mtime;
    struct pc_timespec_ st_mtimespec;
};
struct _stat64 {
    unsigned short st_mode;
    long long st_size;
    long long st_mtime;
    struct pc_timespec_ st_mtimespec;
};
#pragma pop_macro("st_mtime")
int pc_stat(const char *path, struct _stat *s);
int pc_stat64(const char *path, struct _stat64 *s);
#define _stat(path, s) pc_stat((path), (s))
#define _stat64(path, s) pc_stat64((path), (s))

/* ---- <direct.h>: directories ---------------------------------------------------------------------------- */
int pc_mkdir(const char *path);
#define _mkdir(path) pc_mkdir(path)
int pc_rmdir(const char *path);
#define _rmdir(path) pc_rmdir(path)
char *pc_getcwd(char *buf, int n);
#define _getcwd(buf, n) pc_getcwd((buf), (n))

/* ---- <stdio.h> and <stdlib.h> functions taking paths -------------------------------------------------------- */
FILE *pc_fopen(const char *path, const char *mode);
#define fopen(path, mode) pc_fopen((path), (mode))
int pc_remove(const char *path);
#define remove(path) pc_remove(path)
int pc_rename(const char *a, const char *b);
#define rename(a, b) pc_rename((a), (b))
char *pc_fullpath(char *out, const char *path, size_t n);   /* the path need not exist (as on Windows) */
#define _fullpath(out, path, n) pc_fullpath((out), (path), (size_t)(n))
/* the program's own path in Windows form ('\' separators), as the coverage file's name code expects */
int _get_pgmptr(char **out);

int pc_stricmp(const char *a, const char *b);
int pc_strnicmp(const char *a, const char *b, size_t n);
#define _stricmp(a, b) pc_stricmp((a), (b))
#define _strnicmp(a, b, n) pc_strnicmp((a), (b), (n))
char *pc_strdup(const char *s);
#define _strdup(s) pc_strdup(s)

/* macOS only, for the harness's copies of the data directory: an APFS clone of src at dst (the same bytes and no
   new space; dst must not exist).  0 on success, else -1 and the caller copies the bytes itself. */
int pc_clonefile(const char *src, const char *dst);

/* ---- _findfirst / _findnext / _findclose --------------------------------------------------------------------- */
#define _A_NORMAL 0x00u
#define _A_RDONLY 0x01u
#define _A_SUBDIR 0x10u
#define _A_ARCH 0x20u
struct _finddata_t {
    unsigned attrib;
    long long time_create, time_access, time_write;
    unsigned long size;
    char name[260];
};
intptr_t _findfirst(const char *spec, struct _finddata_t *d);
int _findnext(intptr_t h, struct _finddata_t *d);
int _findclose(intptr_t h);

#endif /* !_WIN32 */
#endif /* CIV_POSIX_COMPAT_H */
