/* Bounded read-only access to graphics tables/text in the Amiga executable.
 * This is a file parser, not a loader or an interpreter. */
#include <stddef.h>
#include <stdint.h>
#include "amiga_resource.h"

typedef struct AhReader { const uint8_t *data; uint32_t size, pos; int error; } AhReader;
static uint32_t word(AhReader *r)
{
    const uint8_t *p;
    if (r->error || r->pos > r->size || r->size - r->pos < 4u) { r->error = 1; return 0u; }
    p = r->data + r->pos; r->pos += 4u;
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static int skip_words(AhReader *r, uint32_t count)
{
    if (r->error || r->pos > r->size || count > (r->size - r->pos) / 4u) { r->error = 1; return 0; }
    r->pos += count * 4u;
    return 1;
}
int amiga_hunk_view(const uint8_t *data, uint32_t size, unsigned index,
                    const uint8_t **body, uint32_t *body_size)
{
    AhReader r;
    uint32_t allocations[256], count, i, selected_size = 0u;
    const uint8_t *selected = NULL;
    if (body != NULL) *body = NULL;
    if (body_size != NULL) *body_size = 0u;
    if (data == NULL || size > AMIGA_RESOURCE_MAX) return AMIGA_RESOURCE_RANGE;
    r.data = data; r.size = size; r.pos = 0u; r.error = 0;
    if (word(&r) != 1011u || word(&r) != 0u) return AMIGA_RESOURCE_FORMAT;
    count = word(&r);
    if (count == 0u || count > 256u || index >= count || word(&r) != 0u || word(&r) != count - 1u)
        return AMIGA_RESOURCE_FORMAT;
    for (i = 0u; i < count; i++) {
        uint32_t allocation = word(&r);
        /* Extended memory attributes require an additional word, unsupported
           by the supplied ordinary HUNK format. CHIP/FAST flags are harmless. */
        if ((allocation >> 30) == 3u) return AMIGA_RESOURCE_UNSUPPORTED;
        allocations[i] = allocation & 0x3fffffffu;
        if (allocations[i] > AMIGA_RESOURCE_MAX / 4u) return AMIGA_RESOURCE_RANGE;
    }
    for (i = 0u; i < count && !r.error; i++) {
        uint32_t kind = word(&r) & 0x3fffffffu;
        uint32_t words = word(&r), bytes;
        int ended = 0;
        if (kind < 1001u || kind > 1003u || words > allocations[i]) return AMIGA_RESOURCE_FORMAT;
        bytes = words * 4u;
        if (kind != 1003u) {
            uint32_t start = r.pos;
            if (!skip_words(&r, words)) return AMIGA_RESOURCE_TRUNCATED;
            if (i == index) { selected = data + start; selected_size = bytes; }
        }
        while (!r.error && !ended) {
            uint32_t tag = word(&r), n;
            if (tag == 1010u) { ended = 1; continue; }
            if (tag == 1004u) {
                while ((n = word(&r)) != 0u && !r.error) {
                    uint32_t target = word(&r), k;
                    if (target >= count || n > (r.size - r.pos) / 4u) return AMIGA_RESOURCE_FORMAT;
                    for (k = 0u; k < n; k++) {
                        uint32_t at = word(&r);
                        if ((at & 1u) != 0u || bytes < 4u || at > bytes - 4u) return AMIGA_RESOURCE_FORMAT;
                    }
                }
            } else if (tag == 1008u) {
                while ((n = word(&r)) != 0u && !r.error) {
                    if (!skip_words(&r, n)) break;
                    (void)word(&r);
                }
            } else if (tag == 1009u) {
                n = word(&r);
                (void)skip_words(&r, n);
            } else return AMIGA_RESOURCE_UNSUPPORTED;
        }
    }
    if (r.error) return AMIGA_RESOURCE_TRUNCATED;
    if (r.pos != size) return AMIGA_RESOURCE_FORMAT;
    if (body != NULL) *body = selected;
    if (body_size != NULL) *body_size = selected_size;
    return AMIGA_RESOURCE_OK;
}
