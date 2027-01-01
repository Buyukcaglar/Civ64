/*
 * civ64_cfg.c - the settings file %LOCALAPPDATA%\civ64\civ64.cfg (civ64_cfg.h).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdlib.h>
#include <string.h>

#include "civ64_cfg.h"

/* FOLDERID_LocalAppData {F1B32785-6FBA-4FCF-9D55-7B8E7F157091} (KnownFolders.h), defined here so
 * that no GUID library is needed */
static const GUID g_local_app_data = {0xF1B32785u, 0x6FBAu, 0x4FCFu,
                                      {0x9Du, 0x55u, 0x7Bu, 0x8Eu, 0x7Fu, 0x15u, 0x70u, 0x91u}};

int civ64_user_root(wchar_t *out, size_t n)
{
    PWSTR base = NULL;
    size_t len;
    DWORD k;
    if (n == 0u) {
        return -1;
    }
    out[0] = L'\0';
    /* DISPLAY-69 (tests only, as the macOS build's CIV64_SETTINGS_DIR): a probe's own settings folder, so that a
     * probe never reads or writes the player's civ64.cfg and graphics-mods.cfg; unset or empty: the player's */
    k = GetEnvironmentVariableW(L"CIV64_SETTINGS_DIR", out, (DWORD)(n > 0xFFFFu ? 0xFFFFu : n));
    if (k > 0u && (size_t)k < n && n >= 12u && (size_t)k + 12u <= n) {
        return 0;                              /* room for "\civ64.cfg" after it (civ64_cfg_load) */
    }
    out[0] = L'\0';
    if (FAILED(SHGetKnownFolderPath(&g_local_app_data, KF_FLAG_DEFAULT, NULL, &base)) ||
        base == NULL) {
        CoTaskMemFree(base);
        return -1;
    }
    len = wcslen(base);
    if (len + 7u > n) {                        /* "\civ64" and the terminator */
        CoTaskMemFree(base);
        return -1;
    }
    memcpy(out, base, len * sizeof(wchar_t));
    memcpy(out + len, L"\\civ64", 7u * sizeof(wchar_t));
    CoTaskMemFree(base);
    return 0;
}

static int key_ok(const char *k)
{
    size_t i;
    size_t n = strlen(k);
    if (n == 0u || n >= CIV64_CFG_KEY) {
        return 0;
    }
    for (i = 0u; i < n; i++) {
        char c = k[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '.')) {
            return 0;
        }
    }
    return 1;
}

/* one line of the file (UTF-8, without its end) into the set */
static void add_line(Civ64Cfg *c, const char *s, size_t len)
{
    Civ64CfgLine *l;
    const char *eq = (const char *)memchr(s, '=', len);
    char key[CIV64_CFG_KEY];
    size_t kl = eq != NULL ? (size_t)(eq - s) : 0u;
    int i;
    int w;
    if (c->count >= CIV64_CFG_LINES) {
        return;
    }
    key[0] = '\0';
    if (eq != NULL && s[0] != '#' && kl < CIV64_CFG_KEY) {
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
    w = len == 0u ? 0 : MultiByteToWideChar(CP_UTF8, 0, s, (int)len, l->value, CIV64_CFG_VALUE - 1);
    if (w <= 0 && len != 0u) {
        w = 0;                                 /* not UTF-8 or too long: an empty value */
    }
    l->value[w] = L'\0';
}

void civ64_cfg_load(Civ64Cfg *c, const wchar_t *root)
{
    HANDLE h;
    LARGE_INTEGER sz;
    char *buf;
    DWORD got = 0u;
    size_t i;
    size_t start = 0u;
    size_t rl;
    memset(c, 0, sizeof *c);
    if (root == NULL || root[0] == L'\0') {
        return;
    }
    rl = wcslen(root);
    if (rl + 12u > CIV64_CFG_VALUE) {
        return;
    }
    memcpy(c->path, root, rl * sizeof(wchar_t));
    memcpy(c->path + rl, L"\\civ64.cfg", 11u * sizeof(wchar_t));
    h = CreateFileW(c->path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return;                                /* the first start */
    }
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (LONGLONG)CIV64_CFG_MAX_BYTES) {
        CloseHandle(h);
        return;
    }
    buf = (char *)malloc((size_t)sz.QuadPart + 1u);
    if (buf == NULL || !ReadFile(h, buf, (DWORD)sz.QuadPart, &got, NULL) ||
        got != (DWORD)sz.QuadPart) {
        free(buf);
        CloseHandle(h);
        return;
    }
    CloseHandle(h);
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

const wchar_t *civ64_cfg_get(const Civ64Cfg *c, const char *key)
{
    int i;
    for (i = 0; i < c->count; i++) {
        if (c->line[i].key[0] != '\0' && strcmp(c->line[i].key, key) == 0) {
            return c->line[i].value;
        }
    }
    return NULL;
}

int civ64_cfg_set(Civ64Cfg *c, const char *key, const wchar_t *value)
{
    size_t vl = wcslen(value);
    int i;
    if (!key_ok(key) || vl >= CIV64_CFG_VALUE || wcschr(value, L'\n') != NULL ||
        wcschr(value, L'\r') != NULL) {
        return -1;
    }
    for (i = 0; i < c->count && strcmp(c->line[i].key, key) != 0; i++) {
    }
    if (i == c->count) {
        if (c->count >= CIV64_CFG_LINES) {
            return -1;
        }
        c->count++;
        strcpy(c->line[i].key, key);
    }
    memcpy(c->line[i].value, value, (vl + 1u) * sizeof(wchar_t));
    return 0;
}

/* extension LP: the key wheel_zoom (civ64_cfg.h) */
int civ64_cfg_wheel_zoom(const Civ64Cfg *c)
{
    const wchar_t *v = civ64_cfg_get(c, "wheel_zoom");
    if (v != NULL && wcscmp(v, L"1") == 0) {
        return 1;
    }
    if (v != NULL && wcscmp(v, L"0") == 0) {
        return 0;
    }
    return -1;
}

int civ64_cfg_set_wheel_zoom(Civ64Cfg *c, int on)
{
    return civ64_cfg_set(c, "wheel_zoom", on ? L"1" : L"0");
}

/* extension WL: the key windowless (civ64_cfg.h) */
int civ64_cfg_windowless(const Civ64Cfg *c)
{
    const wchar_t *v = civ64_cfg_get(c, "windowless");
    if (v != NULL && wcscmp(v, L"1") == 0) {
        return 1;
    }
    if (v != NULL && wcscmp(v, L"0") == 0) {
        return 0;
    }
    return -1;
}

int civ64_cfg_set_windowless(Civ64Cfg *c, int on)
{
    return civ64_cfg_set(c, "windowless", on ? L"1" : L"0");
}

/* ---- extension UX3 (begin): the key aspect_4_3; the keys aspect (before UX2) and aspect_320x200 (UX2) are
 * never read and go at every save (civ64_cfg.h) ---- */
int civ64_cfg_aspect(const Civ64Cfg *c)
{
    const wchar_t *v = civ64_cfg_get(c, "aspect_4_3");
    if (v != NULL && wcscmp(v, L"1") == 0) {
        return 1;
    }
    if (v != NULL && wcscmp(v, L"0") == 0) {
        return 0;
    }
    return -1;
}

/* extension A43: the key aspect_play_4_3 (civ64_cfg.h) */
int civ64_cfg_aspect_play(const Civ64Cfg *c)
{
    const wchar_t *v = civ64_cfg_get(c, "aspect_play_4_3");
    if (v != NULL && wcscmp(v, L"1") == 0) {
        return 1;
    }
    if (v != NULL && wcscmp(v, L"0") == 0) {
        return 0;
    }
    return -1;
}

int civ64_cfg_set_aspect_play(Civ64Cfg *c, int chosen)
{
    if (chosen < 0) {
        return 0;                              /* no choice in this run: the key stays as it is */
    }
    return civ64_cfg_set(c, "aspect_play_4_3", chosen ? L"1" : L"0");
}

int civ64_cfg_set_aspect(Civ64Cfg *c, int chosen)
{
    (void)civ64_cfg_unset(c, "aspect");
    (void)civ64_cfg_unset(c, "aspect_320x200");
    if (chosen < 0) {
        return 0;                              /* no choice in this run: aspect_4_3 stays as it is */
    }
    return civ64_cfg_set(c, "aspect_4_3", chosen ? L"1" : L"0");
}
/* ---- extension UX3 (end) ---- */

int civ64_cfg_unset(Civ64Cfg *c, const char *key)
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

int civ64_cfg_save(const Civ64Cfg *c)
{
    wchar_t tmp[CIV64_CFG_VALUE + 8];
    wchar_t dir[CIV64_CFG_VALUE];
    wchar_t *slash;
    char *buf;
    size_t used = 0u;
    size_t cap = CIV64_CFG_MAX_BYTES;
    int i;
    HANDLE h;
    DWORD put = 0u;
    BOOL ok;
    if (c->path[0] == L'\0') {
        return -1;
    }
    wcscpy(dir, c->path);
    slash = wcsrchr(dir, L'\\');
    if (slash == NULL) {
        return -1;
    }
    *slash = L'\0';
    if (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return -1;
    }
    buf = (char *)malloc(cap);
    if (buf == NULL) {
        return -1;
    }
    for (i = 0; i < c->count; i++) {
        const Civ64CfgLine *l = &c->line[i];
        size_t kl = strlen(l->key);
        int n;
        int room;
        if (used + kl + 4u > cap) {
            free(buf);
            return -1;
        }
        if (kl != 0u) {
            memcpy(buf + used, l->key, kl);
            used += kl;
            buf[used++] = '=';
        }
        room = (int)(cap - used - 2u);         /* at least 1: the terminator fits */
        n = l->value[0] == L'\0'
                ? 0
                : WideCharToMultiByte(CP_UTF8, 0, l->value, -1, buf + used, room, NULL, NULL);
        if (n > 0) {
            used += (size_t)n - 1u;            /* without the terminator */
        } else if (l->value[0] != L'\0') {
            free(buf);
            return -1;
        }
        buf[used++] = '\r';
        buf[used++] = '\n';
    }
    swprintf(tmp, sizeof tmp / sizeof tmp[0], L"%ls.tmp", c->path);
    h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        free(buf);
        return -1;
    }
    ok = WriteFile(h, buf, (DWORD)used, &put, NULL) && put == (DWORD)used && FlushFileBuffers(h);
    CloseHandle(h);
    free(buf);
    if (!ok || !MoveFileExW(tmp, c->path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        (void)DeleteFileW(tmp);
        return -1;
    }
    return 0;
}

/* OPT-STATE-003: the candidate becomes the saved set only when written (civ64_cfg.h) */
int civ64_cfg_commit(Civ64Cfg *saved, const Civ64Cfg *candidate)
{
    int r = 0;
    if (candidate->path[0] == L'\0') {
        r = 1;                                 /* no per-user folder: the run's set only */
    } else if (civ64_cfg_save(candidate) != 0) {
        return -1;
    }
    if (saved != candidate) {
        *saved = *candidate;
    }
    return r;
}
