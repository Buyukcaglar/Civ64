/*
 * json.c - a reader of JSON documents held in memory (MODERN-03a; json.h).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "json.h"

typedef struct Ps {
    JsonDoc *d;
    const uint8_t *s;
    size_t n, i;
    const char *why;
} Ps;

static void ws(Ps *p)
{
    while (p->i < p->n && (p->s[p->i] == ' ' || p->s[p->i] == '\t' || p->s[p->i] == '\n' || p->s[p->i] == '\r')) {
        p->i++;
    }
}

static uint32_t new_node(Ps *p, uint8_t type)
{
    JsonDoc *d = p->d;
    if (d->count == d->cap) {
        uint32_t cap = d->cap != 0u ? 2u * d->cap : 64u;
        JsonNode *m = (JsonNode *)host_alloc((size_t)cap * sizeof *m);
        if (d->node != NULL) {
            memcpy(m, d->node, (size_t)d->count * sizeof *m);
            host_free(d->node);
        }
        d->node = m;
        d->cap = cap;
    }
    memset(&d->node[d->count], 0, sizeof d->node[0]);
    d->node[d->count].type = type;
    return d->count++;
}

static void put(Ps *p, uint8_t c)
{
    p->d->strs[p->d->nstrs++] = (char)c;      /* capstrs covers every string (json_parse) */
}

static void put_utf8(Ps *p, uint32_t cp)
{
    if (cp < 0x80u) {
        put(p, (uint8_t)cp);
    } else if (cp < 0x800u) {
        put(p, (uint8_t)(0xC0u | (cp >> 6)));
        put(p, (uint8_t)(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        put(p, (uint8_t)(0xE0u | (cp >> 12)));
        put(p, (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu)));
        put(p, (uint8_t)(0x80u | (cp & 0x3Fu)));
    } else {
        put(p, (uint8_t)(0xF0u | (cp >> 18)));
        put(p, (uint8_t)(0x80u | ((cp >> 12) & 0x3Fu)));
        put(p, (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu)));
        put(p, (uint8_t)(0x80u | (cp & 0x3Fu)));
    }
}

static int hex4(Ps *p, uint32_t *v)
{
    uint32_t k;
    *v = 0u;
    if (p->n - p->i < 4u) {
        return -1;
    }
    for (k = 0; k < 4u; k++) {
        uint8_t c = p->s[p->i++];
        uint32_t d = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10)
                     : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 16u;
        if (d == 16u) {
            return -1;
        }
        *v = (*v << 4) | d;
    }
    return 0;
}

/* a string at p->i (the quote): its offset in strs and length */
static int string(Ps *p, size_t *off, size_t *len)
{
    p->i++;
    *off = p->d->nstrs;
    for (;;) {
        uint8_t c;
        if (p->i >= p->n) {
            p->why = "A string does not end.";
            return -1;
        }
        c = p->s[p->i++];
        if (c == '"') {
            break;
        }
        if (c < 0x20u) {
            p->why = "A string holds a control character.";
            return -1;
        }
        if (c != '\\') {
            put(p, c);
            continue;
        }
        if (p->i >= p->n) {
            p->why = "A string does not end.";
            return -1;
        }
        c = p->s[p->i++];
        switch (c) {
        case '"': put(p, '"'); break;
        case '\\': put(p, '\\'); break;
        case '/': put(p, '/'); break;
        case 'b': put(p, 8u); break;
        case 'f': put(p, 12u); break;
        case 'n': put(p, 10u); break;
        case 'r': put(p, 13u); break;
        case 't': put(p, 9u); break;
        case 'u': {
            uint32_t cp;
            if (hex4(p, &cp) != 0) {
                p->why = "A \\u escape is not four hex digits.";
                return -1;
            }
            if (cp >= 0xD800u && cp < 0xDC00u) {
                uint32_t lo;
                size_t save = p->i;
                if (p->n - p->i >= 6u && p->s[p->i] == '\\' && p->s[p->i + 1u] == 'u') {
                    p->i += 2u;
                    if (hex4(p, &lo) == 0 && lo >= 0xDC00u && lo < 0xE000u) {
                        cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
                    } else {
                        p->i = save;
                        cp = 0xFFFDu;
                    }
                } else {
                    cp = 0xFFFDu;
                }
            } else if (cp >= 0xDC00u && cp < 0xE000u) {
                cp = 0xFFFDu;
            }
            put_utf8(p, cp);
            break;
        }
        default:
            p->why = "A string holds an unknown escape.";
            return -1;
        }
    }
    *len = p->d->nstrs - *off;
    put(p, 0u);
    return 0;
}

static int value(Ps *p, uint32_t *out, int depth);

static int container(Ps *p, uint32_t self, int obj, int depth)
{
    uint32_t last = 0u;
    uint8_t close = obj ? '}' : ']';
    p->i++;
    ws(p);
    if (p->i < p->n && p->s[p->i] == close) {
        p->i++;
        return 0;
    }
    for (;;) {
        size_t koff = 0u;
        size_t klen = 0u;
        uint32_t kid;
        ws(p);
        if (obj) {
            if (p->i >= p->n || p->s[p->i] != '"') {
                p->why = "An object member does not start with a string key.";
                return -1;
            }
            if (string(p, &koff, &klen) != 0) {
                return -1;
            }
            ws(p);
            if (p->i >= p->n || p->s[p->i] != ':') {
                p->why = "An object member has no ':'.";
                return -1;
            }
            p->i++;
        }
        if (value(p, &kid, depth + 1) != 0) {
            return -1;
        }
        if (obj) {
            p->d->node[kid].key = (const char *)(uintptr_t)(koff + 1u);   /* an offset until the end */
        }
        if (last == 0u) {
            p->d->node[self].first = kid;
        } else {
            p->d->node[last].next = kid;
        }
        last = kid;
        p->d->node[self].n++;
        ws(p);
        if (p->i < p->n && p->s[p->i] == ',') {
            p->i++;
            continue;
        }
        if (p->i < p->n && p->s[p->i] == close) {
            p->i++;
            return 0;
        }
        p->why = obj ? "An object is not closed by '}'." : "An array is not closed by ']'.";
        return -1;
    }
}

static int value(Ps *p, uint32_t *out, int depth)
{
    uint8_t c;
    ws(p);
    if (p->i >= p->n) {
        p->why = "A value is missing.";
        return -1;
    }
    c = p->s[p->i];
    if (c == '{' || c == '[') {
        uint32_t self;
        if (depth >= JSON_MAX_DEPTH) {          /* the root container is depth 0: JSON_MAX_DEPTH levels */
            p->why = "The document is nested too deeply.";
            return -1;
        }
        self = new_node(p, c == '{' ? JSON_OBJECT : JSON_ARRAY);
        *out = self;
        return container(p, self, c == '{', depth);
    }
    if (c == '"') {
        size_t off;
        size_t len;
        uint32_t self = new_node(p, JSON_STRING);
        *out = self;
        if (string(p, &off, &len) != 0) {
            return -1;
        }
        p->d->node[self].str = (const char *)(uintptr_t)(off + 1u);
        p->d->node[self].len = len;
        return 0;
    }
    if (p->n - p->i >= 4u && memcmp(p->s + p->i, "true", 4u) == 0) {
        p->i += 4u;
        *out = new_node(p, JSON_TRUE);
        return 0;
    }
    if (p->n - p->i >= 5u && memcmp(p->s + p->i, "false", 5u) == 0) {
        p->i += 5u;
        *out = new_node(p, JSON_FALSE);
        return 0;
    }
    if (p->n - p->i >= 4u && memcmp(p->s + p->i, "null", 4u) == 0) {
        p->i += 4u;
        *out = new_node(p, JSON_NULL);
        return 0;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char buf[64];
        size_t k = 0u;
        size_t st = p->i;
        uint32_t self;
        if (p->s[p->i] == '-') {
            p->i++;
        }
        if (p->i >= p->n || !(p->s[p->i] >= '0' && p->s[p->i] <= '9')) {
            p->why = "A number has no digits.";
            return -1;
        }
        if (p->s[p->i] == '0') {
            p->i++;
        } else {
            while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') {
                p->i++;
            }
        }
        if (p->i < p->n && p->s[p->i] == '.') {
            p->i++;
            if (p->i >= p->n || !(p->s[p->i] >= '0' && p->s[p->i] <= '9')) {
                p->why = "A number's fraction has no digits.";
                return -1;
            }
            while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') {
                p->i++;
            }
        }
        if (p->i < p->n && (p->s[p->i] == 'e' || p->s[p->i] == 'E')) {
            p->i++;
            if (p->i < p->n && (p->s[p->i] == '+' || p->s[p->i] == '-')) {
                p->i++;
            }
            if (p->i >= p->n || !(p->s[p->i] >= '0' && p->s[p->i] <= '9')) {
                p->why = "A number's exponent has no digits.";
                return -1;
            }
            while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') {
                p->i++;
            }
        }
        self = new_node(p, JSON_NUMBER);
        *out = self;
        k = p->i - st < sizeof buf - 1u ? p->i - st : sizeof buf - 1u;
        memcpy(buf, p->s + st, k);
        buf[k] = '\0';
        p->d->node[self].num = strtod(buf, NULL);
        return 0;
    }
    p->why = "An unexpected character where a value should be.";
    return -1;
}

int json_parse(JsonDoc *d, const uint8_t *s, size_t n, char *err, size_t en)
{
    Ps p;
    uint32_t root = 0u;
    uint32_t i;
    memset(d, 0, sizeof *d);
    memset(&p, 0, sizeof p);
    p.d = d;
    p.s = s;
    p.n = s != NULL ? n : 0u;
    if (p.n >= 3u && s[0] == 0xEFu && s[1] == 0xBBu && s[2] == 0xBFu) {
        p.i = 3u;                             /* a UTF-8 byte order mark */
    }
    d->capstrs = p.n + 1u;                    /* every decoded string is shorter than its source with quotes */
    d->strs = (char *)host_alloc(d->capstrs);
    if (value(&p, &root, 0) == 0) {
        ws(&p);
        if (p.i != p.n) {
            p.why = "Something follows the document's value.";
        }
    } else if (p.why == NULL) {
        p.why = "The document is not valid JSON.";
    }
    if (p.why != NULL) {
        if (err != NULL && en > 0u) {
            snprintf(err, en, "%s (byte %llu)", p.why, (unsigned long long)p.i);
        }
        json_free(d);
        return -1;
    }
    for (i = 0; i < d->count; i++) {          /* the offsets become pointers (strs no longer moves) */
        if (d->node[i].key != NULL) {
            d->node[i].key = d->strs + ((uintptr_t)d->node[i].key - 1u);
        }
        if (d->node[i].str != NULL) {
            d->node[i].str = d->strs + ((uintptr_t)d->node[i].str - 1u);
        }
    }
    return 0;
}

void json_free(JsonDoc *d)
{
    host_free(d->node);
    host_free(d->strs);
    memset(d, 0, sizeof *d);
}

const JsonNode *json_root(const JsonDoc *d)
{
    return d->count != 0u ? &d->node[0] : NULL;
}

const JsonNode *json_first(const JsonDoc *d, const JsonNode *v)
{
    return v != NULL && (v->type == JSON_ARRAY || v->type == JSON_OBJECT) && v->first != 0u ? &d->node[v->first]
                                                                                          : NULL;
}

const JsonNode *json_next(const JsonDoc *d, const JsonNode *v)
{
    return v != NULL && v->next != 0u ? &d->node[v->next] : NULL;
}

const JsonNode *json_get(const JsonDoc *d, const JsonNode *obj, const char *key)
{
    const JsonNode *m;
    if (obj == NULL || obj->type != JSON_OBJECT) {
        return NULL;
    }
    for (m = json_first(d, obj); m != NULL; m = json_next(d, m)) {
        if (m->key != NULL && strcmp(m->key, key) == 0) {
            return m;
        }
    }
    return NULL;
}

const JsonNode *json_at(const JsonDoc *d, const JsonNode *arr, uint32_t i)
{
    const JsonNode *m;
    if (arr == NULL || arr->type != JSON_ARRAY) {
        return NULL;
    }
    for (m = json_first(d, arr); m != NULL && i > 0u; m = json_next(d, m)) {
        i--;
    }
    return m;
}

double json_num(const JsonNode *v, double dflt)
{
    return v != NULL && v->type == JSON_NUMBER ? v->num : dflt;
}

const char *json_str(const JsonNode *v, const char *dflt)
{
    return v != NULL && v->type == JSON_STRING ? v->str : dflt;
}

int json_bool(const JsonNode *v, int dflt)
{
    return v != NULL && v->type == JSON_TRUE ? 1 : v != NULL && v->type == JSON_FALSE ? 0 : dflt;
}
