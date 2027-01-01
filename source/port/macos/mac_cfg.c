/*
 * mac_cfg.c - the settings file ~/Library/Application Support/civ64/civ64.cfg (mac_cfg.h; the twin of
 * win64/civ64_cfg.c).
 */
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "mac_cfg.h"

int mac_user_root(char *out, size_t n)
{
    const char *home = getenv("HOME");
    const char *test = getenv("CIV64_SETTINGS_DIR");
    if (n == 0u) {
        return -1;
    }
    out[0] = '\0';
    if (test != NULL && test[0] == '/') {      /* tests: their own per-user folder, never the player's */
        return (size_t)snprintf(out, n, "%s", test) < n ? 0 : -1;
    }
    if (home == NULL || home[0] == '\0') {
        struct passwd *pw = getpwuid(getuid());
        home = pw != NULL ? pw->pw_dir : NULL;
    }
    if (home == NULL || home[0] != '/' ||
        (size_t)snprintf(out, n, "%s/Library/Application Support/civ64", home) >= n) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

static int key_ok(const char *k)
{
    size_t i;
    size_t n = strlen(k);
    if (n == 0u || n >= MAC_CFG_KEY) {
        return 0;
    }
    for (i = 0u; i < n; i++) {
        char c = k[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
              c == '.')) {
            return 0;
        }
    }
    return 1;
}

/* 1 when s[0..len) is well-formed UTF-8 (civ64_cfg.c's MultiByteToWideChar(CP_UTF8) refuses the others) */
static int utf8_ok(const unsigned char *s, size_t len)
{
    size_t i = 0u;
    while (i < len) {
        unsigned c = s[i];
        size_t need;
        size_t k;
        if (c < 0x80u) {
            i++;
            continue;
        }
        if (c >= 0xC2u && c <= 0xDFu) {
            need = 1u;
        } else if ((c & 0xF0u) == 0xE0u) {
            need = 2u;
        } else if (c >= 0xF0u && c <= 0xF4u) {
            need = 3u;
        } else {
            return 0;
        }
        for (k = 1u; k <= need; k++) {
            if (i + k >= len || (s[i + k] & 0xC0u) != 0x80u) {
                return 0;
            }
        }
        i += need + 1u;
    }
    return 1;
}

/* one line of the file (UTF-8, without its end) into the set */
static void add_line(MacCfg *c, const char *s, size_t len)
{
    MacCfgLine *l;
    const char *eq = (const char *)memchr(s, '=', len);
    char key[MAC_CFG_KEY];
    size_t kl = eq != NULL ? (size_t)(eq - s) : 0u;
    int i;
    if (c->count >= MAC_CFG_LINES) {
        return;
    }
    key[0] = '\0';
    if (eq != NULL && s[0] != '#' && kl < MAC_CFG_KEY) {
        memcpy(key, s, kl);
        key[kl] = '\0';
        if (!key_ok(key)) {
            key[0] = '\0';
        }
    }
    if (key[0] != '\0') {
        for (i = 0; i < c->count; i++) {       /* a later line of the same key wins */
            if (strcmp(c->line[i].key, key) == 0) {
                break;
            }
        }
        l = &c->line[i];
        if (i == c->count) {
            c->count++;
        }
        memcpy(l->key, key, kl + 1u);
        s += kl + 1u;
        len -= kl + 1u;
    } else {
        l = &c->line[c->count++];
        l->key[0] = '\0';
    }
    if (len >= MAC_CFG_VALUE || !utf8_ok((const unsigned char *)s, len)) {
        len = 0u;                              /* not UTF-8 or too long: an empty value */
    }
    memcpy(l->value, s, len);
    l->value[len] = '\0';
}

void mac_cfg_load(MacCfg *c, const char *root)
{
    FILE *f;
    char *buf;
    long sz;
    size_t got;
    size_t i;
    size_t start = 0u;
    memset(c, 0, sizeof *c);
    if (root == NULL || root[0] == '\0' ||
        (size_t)snprintf(c->path, sizeof c->path, "%s/civ64.cfg", root) >= sizeof c->path) {
        c->path[0] = '\0';
        return;
    }
    f = fopen(c->path, "rb");
    if (f == NULL) {
        return;                                /* the first start */
    }
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) <= 0 || sz > (long)MAC_CFG_MAX_BYTES ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return;
    }
    buf = (char *)malloc((size_t)sz + 1u);
    if (buf == NULL || (got = fread(buf, 1u, (size_t)sz, f)) != (size_t)sz) {
        free(buf);
        fclose(f);
        return;
    }
    fclose(f);
    if (got >= 3u && (unsigned char)buf[0] == 0xEFu && (unsigned char)buf[1] == 0xBBu &&
        (unsigned char)buf[2] == 0xBFu) {
        start = 3u;                            /* a byte-order mark */
    }
    for (i = start; i <= got; i++) {
        if (i == got || buf[i] == '\n') {
            size_t end = i;
            if (end > start && buf[end - 1u] == '\r') {
                end--;
            }
            if (end > start || i < got) {
                add_line(c, buf + start, end - start);
            }
            start = i + 1u;
        }
    }
    free(buf);
}

const char *mac_cfg_get(const MacCfg *c, const char *key)
{
    int i;
    for (i = 0; i < c->count; i++) {
        if (c->line[i].key[0] != '\0' && strcmp(c->line[i].key, key) == 0) {
            return c->line[i].value;
        }
    }
    return NULL;
}

int mac_cfg_set(MacCfg *c, const char *key, const char *value)
{
    size_t vl = strlen(value);
    int i;
    if (!key_ok(key) || vl >= MAC_CFG_VALUE || strchr(value, '\n') != NULL || strchr(value, '\r') != NULL) {
        return -1;
    }
    for (i = 0; i < c->count && strcmp(c->line[i].key, key) != 0; i++) {
    }
    if (i == c->count) {
        if (c->count >= MAC_CFG_LINES) {
            return -1;
        }
        c->count++;
        strcpy(c->line[i].key, key);
    }
    memcpy(c->line[i].value, value, vl + 1u);
    return 0;
}

int mac_cfg_unset(MacCfg *c, const char *key)
{
    int i;
    int k = 0;
    int removed = 0;
    for (i = 0; i < c->count; i++) {
        if (c->line[i].key[0] != '\0' && strcmp(c->line[i].key, key) == 0) {
            removed++;
            continue;
        }
        if (k != i) {
            c->line[k] = c->line[i];
        }
        k++;
    }
    c->count = k;
    return removed;
}

int mac_cfg_save(const MacCfg *c)
{
    char tmp[MAC_CFG_VALUE + 8];
    char dir[MAC_CFG_VALUE];
    char *slash;
    char *buf;
    size_t used = 0u;
    int i;
    FILE *f;
    int ok;
    if (c->path[0] == '\0') {
        return -1;
    }
    memcpy(dir, c->path, sizeof dir);
    slash = strrchr(dir, '/');
    if (slash == NULL) {
        return -1;
    }
    *slash = '\0';
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    buf = (char *)malloc(MAC_CFG_MAX_BYTES);
    if (buf == NULL) {
        return -1;
    }
    for (i = 0; i < c->count; i++) {
        const MacCfgLine *l = &c->line[i];
        size_t need = strlen(l->key) + 1u + strlen(l->value) + 2u;
        if (used + need >= MAC_CFG_MAX_BYTES) {
            break;
        }
        used += (size_t)snprintf(buf + used, MAC_CFG_MAX_BYTES - used, l->key[0] != '\0' ? "%s=%s\n" : "%s%s\n",
                                 l->key, l->value);
    }
    snprintf(tmp, sizeof tmp, "%s.tmp", c->path);
    f = fopen(tmp, "wb");
    if (f == NULL) {
        free(buf);
        return -1;
    }
    ok = fwrite(buf, 1u, used, f) == used;
    ok = fclose(f) == 0 && ok;
    free(buf);
    if (!ok || rename(tmp, c->path) != 0) {
        (void)unlink(tmp);
        return -1;
    }
    return 0;
}

int mac_cfg_flag(const MacCfg *c, const char *key)
{
    const char *v = mac_cfg_get(c, key);
    if (v != NULL && strcmp(v, "1") == 0) {
        return 1;
    }
    if (v != NULL && strcmp(v, "0") == 0) {
        return 0;
    }
    return -1;
}

int mac_cfg_set_flag(MacCfg *c, const char *key, int on)
{
    return mac_cfg_set(c, key, on ? "1" : "0");
}

int mac_cfg_set_aspect(MacCfg *c, int chosen)
{
    (void)mac_cfg_unset(c, "aspect");
    (void)mac_cfg_unset(c, "aspect_320x200");
    if (chosen < 0) {
        return 0;                              /* no choice in this run: aspect_4_3 stays as it is */
    }
    return mac_cfg_set(c, "aspect_4_3", chosen ? "1" : "0");
}

int mac_cfg_set_aspect_play(MacCfg *c, int chosen)
{
    if (chosen < 0) {
        return 0;
    }
    return mac_cfg_set(c, "aspect_play_4_3", chosen ? "1" : "0");
}
