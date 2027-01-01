/*
 * mac_mods.c - the list of graphics mods on the Mac (mac_mods.h; the twin of win64/civ64_locate.c's civ64_mods_*).
 */
#include "mac_mods.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../platform/w16/host.h"

#define MODS_FILE_MAX (64u * 1024u * 1024u)    /* the list's file (civ64_locate.c) */

static int mm_join(char out[MAC_PATH], const char *dir, const char *name)
{
    size_t a = strlen(dir), b = strlen(name);
    int sep = a > 0u && dir[a - 1u] != '/';
    if (a + (size_t)sep + b + 1u > MAC_PATH) {
        out[0] = '\0';
        return -1;
    }
    memcpy(out, dir, a);
    if (sep) out[a++] = '/';
    memcpy(out + a, name, b + 1u);
    return 0;
}

int mac_mods_file(const char *root, char out[MAC_PATH])
{
    out[0] = '\0';
    return root == NULL || root[0] == '\0' ? -1 : mm_join(out, root, GMODLIST_FILE);
}

int mac_mods_load(const char *root, GmodList *l)
{
    char p[MAC_PATH];
    struct stat st;
    FILE *f;
    char *b;
    size_t got;
    gmodlist_free(l);
    if (mac_mods_file(root, p) != 0 || stat(p, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;                              /* the first start, or no per-user folder */
    }
    if (st.st_size < 0 || (uint64_t)st.st_size > MODS_FILE_MAX || (f = fopen(p, "rb")) == NULL) {
        return -1;
    }
    b = (char *)malloc((size_t)st.st_size + 1u);
    if (b == NULL) {
        fclose(f);
        return -1;
    }
    got = fread(b, 1u, (size_t)st.st_size, f);
    fclose(f);
    if (got != (size_t)st.st_size) {
        free(b);
        return -1;
    }
    gmodlist_parse(l, b, got);
    free(b);
    return 1;
}

int mac_mods_save(const char *root, const GmodList *l)
{
    char p[MAC_PATH], tmp[MAC_PATH + 8];
    char *text;
    uint32_t len = 0u;
    int fd, ok;
    if (mac_mods_file(root, p) != 0) {
        return -1;
    }
    if (mkdir(root, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    text = gmodlist_format(l, &len);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        host_free(text);
        return -1;
    }
    ok = len == 0u || write(fd, text, len) == (ssize_t)len;
    ok = fsync(fd) == 0 && ok;
    ok = close(fd) == 0 && ok;
    host_free(text);
    if (!ok || rename(tmp, p) != 0) {
        (void)unlink(tmp);
        return -1;
    }
    return 0;
}

int mac_mods_start(const char *root, MacCfg *cfg, GmodList *l)
{
    const char *old = mac_cfg_get(cfg, "graphics_mod");
    int present = mac_mods_load(root, l) != 0;   /* an unreadable file counts as present: never overwritten here */
    if (present || old == NULL || old[0] == '\0') {
        return 0;
    }
    if (!gmodlist_migrate(l, 0, old, NULL)) {
        return 0;
    }
    if (mac_mods_save(root, l) == 0) {
        (void)mac_cfg_unset(cfg, "graphics_mod");   /* civ64.cfg drops it at its next save */
    }
    return 1;
}

int mac_mods_path(const char *root, const char *entry, char out[MAC_PATH])
{
    char rel[MAC_PATH];
    size_t i, n = entry != NULL ? strlen(entry) : 0u;
    out[0] = '\0';
    if (n == 0u || n >= MAC_PATH) {
        return -1;
    }
    if (entry[0] == '/') {
        memcpy(out, entry, n + 1u);
        return 0;
    }
    if (root == NULL || root[0] == '\0') {
        return -1;
    }
    for (i = 0u; i <= n; i++) {
        rel[i] = entry[i] == '\\' ? '/' : entry[i];
    }
    return mm_join(out, root, rel);
}

/* the entry of dir named `name` ignoring ASCII case, a folder (want_dir) or a regular file (links followed, as the
 * file dialogs do): 1 with its path (of several, the byte-wise smallest name), else 0 */
static int mm_find(const char *dir, const char *name, int want_dir, char out[MAC_PATH])
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char best[MAC_PATH] = "", p[MAC_PATH];
    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        struct stat st;
        if (strcasecmp(e->d_name, name) != 0 || mm_join(p, dir, e->d_name) != 0 || stat(p, &st) != 0) {
            continue;
        }
        if ((want_dir ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode)) && (best[0] == '\0' || strcmp(p, best) < 0)) {
            strcpy(best, p);
        }
    }
    closedir(d);
    if (best[0] == '\0') {
        return 0;
    }
    strcpy(out, best);
    return 1;
}

int mac_mods_entry(const char *root, const char *full, char out[MAC_PATH])
{
    char gd[MAC_PATH];
    size_t n = full != NULL ? strlen(full) : 0u, g;
    out[0] = '\0';
    if (n == 0u || n >= MAC_PATH) {
        return -1;
    }
    if (root != NULL && root[0] != '\0' && (mm_find(root, MAC_GAMEDATA, 1, gd) || mm_join(gd, root, MAC_GAMEDATA) == 0)) {
        g = strlen(gd);
        if (n > g + 1u && strncmp(full, gd, g) == 0 && full[g] == '/' && strchr(full + g + 1u, '/') == NULL) {
            snprintf(out, MAC_PATH, "%s/%s", MAC_GAMEDATA, full + g + 1u);
            return 0;
        }
    }
    memcpy(out, full, n + 1u);
    return 0;
}

int mac_modern_pack(const char *root, char out[MAC_PATH])
{
    char gd[MAC_PATH];
    out[0] = '\0';
    return root != NULL && root[0] != '\0' && mm_find(root, MAC_GAMEDATA, 1, gd) &&
           (mm_find(gd, "civ-modern.zip", 0, out) || mm_find(gd, "civ-modern", 1, out));
}
