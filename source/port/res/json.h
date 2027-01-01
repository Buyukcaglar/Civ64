/*
 * json.h - a reader of JSON documents held in memory (RFC 8259), for Modern packs' manifest.json (MODERN-03a;
 * docs/modern-pack-format.md).  Portable C; no third-party code.
 *
 * The whole document is parsed into a tree of nodes: objects keep their members in order (a repeated key keeps
 * every member; json_get finds the first), strings are decoded to UTF-8 (escapes, \u with surrogate pairs; a lone
 * surrogate becomes U+FFFD), numbers are doubles.  Accepted: one value with optional white space around it, a leading
 * UTF-8 byte order mark.  Refused with a sentence and the byte offset: anything else, control characters in strings,
 * nesting deeper than JSON_MAX_DEPTH.
 */
#ifndef CIV_RES_JSON_H
#define CIV_RES_JSON_H

#include <stddef.h>
#include <stdint.h>

#define JSON_MAX_DEPTH 512

enum { JSON_NULL = 0, JSON_FALSE, JSON_TRUE, JSON_NUMBER, JSON_STRING, JSON_ARRAY, JSON_OBJECT };

typedef struct JsonNode {
    uint8_t type;               /* JSON_* */
    uint32_t n;                 /* an array's or object's member count */
    uint32_t first, next;       /* the first member and the next sibling: node indices, 0 none */
    const char *key;            /* an object member's key (UTF-8, NUL-terminated), else NULL */
    const char *str;            /* a string's value (UTF-8, NUL-terminated; may hold NUL from \u0000) */
    size_t len;                 /* its length in bytes */
    double num;
} JsonNode;

typedef struct JsonDoc {
    JsonNode *node;             /* node[0] is the root (host_alloc) */
    uint32_t count, cap;
    char *strs;                 /* the decoded strings and keys (host_alloc) */
    size_t nstrs, capstrs;
} JsonDoc;

/* Parses s[0..n): 0, or -1 with a sentence in err (the document is then empty, nothing to free). */
int json_parse(JsonDoc *d, const uint8_t *s, size_t n, char *err, size_t en);
void json_free(JsonDoc *d);

const JsonNode *json_root(const JsonDoc *d);
const JsonNode *json_first(const JsonDoc *d, const JsonNode *v);     /* NULL: none or not a container */
const JsonNode *json_next(const JsonDoc *d, const JsonNode *v);      /* NULL: the last */
const JsonNode *json_get(const JsonDoc *d, const JsonNode *obj, const char *key);   /* NULL: none */
const JsonNode *json_at(const JsonDoc *d, const JsonNode *arr, uint32_t i);         /* NULL: none */
/* typed reads: the value, or `dflt` when v is NULL or of another type */
double json_num(const JsonNode *v, double dflt);
const char *json_str(const JsonNode *v, const char *dflt);
int json_bool(const JsonNode *v, int dflt);

#endif /* CIV_RES_JSON_H */
