/* No DOS decoding, tables, layouts or global store are borrowed here. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "host.h"
#include "pamiga_assets.h"
#include "pamiga_registry.h"
static const char amiga_edition[] = "Civilization (TM) - Version 855.04";

typedef struct PamigaResource {
    AmigaImage image;
    AmigaFont font;
    AmigaBuffer text;
} PamigaResource;
struct PamigaAssets {
    PamigaResource resource[PAMIGA_RESOURCE_COUNT];
    const uint8_t *hunk[256];
    uint32_t hunk_size[256];
};

static unsigned lower(unsigned ch)
{
    return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
}
static int equal_name(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0' && lower((unsigned char)*a) == lower((unsigned char)*b)) { a++; b++; }
    return *a == '\0' && *b == '\0';
}
static int resource_index(const char *name)
{
    unsigned i;
    if (name == NULL) return -1;
    for (i = 0u; i < PAMIGA_RESOURCE_COUNT; i++) {
        if (equal_name(name, pamiga_registry[i].name)) return (int)i;
    }
    return -1;
}
void pamiga_assets_close(PamigaAssets *assets)
{
    unsigned i;
    if (assets == NULL) return;
    for (i = 0u; i < PAMIGA_RESOURCE_COUNT; i++) {
        amiga_image_free(&assets->resource[i].image);
        amiga_font_free(&assets->resource[i].font);
        amiga_buffer_free(&assets->resource[i].text);
    }
    host_free(assets);
}
PamigaAssets *pamiga_assets_open(PamigaRead read, void *ctx, char *error, uint32_t error_size)
{
    PamigaAssets *assets;
    unsigned i;
    const char *reason = "No Amiga source was selected", *name = "Amiga files";
    if (error != NULL && error_size > 0u) error[0] = '\0';
    if (read == NULL) {
        if (error != NULL && error_size > 0u) (void)snprintf(error, error_size, "%s", reason);
        return NULL;
    }
    assets = (PamigaAssets *)host_alloc(sizeof *assets);
    for (i = 0u; i < PAMIGA_RESOURCE_COUNT; i++) {
        const PamigaResourceSpec *spec = &pamiga_registry[i];
        PamigaResource *entry = &assets->resource[i];
        AmigaBuffer raw;
        uint8_t *packed;
        int size, result;
        name = spec->name;
        size = read(ctx, name, NULL, 0u);
        if (size <= 0 || (uint32_t)size > AMIGA_RESOURCE_MAX) { reason = "missing, empty or too large"; goto fail; }
        packed = (uint8_t *)host_alloc((size_t)size);
        if (read(ctx, name, packed, (uint32_t)size) != size) {
            host_free(packed); reason = "could not be read completely"; goto fail;
        }
        result = amiga_resource_unpack(packed, (uint32_t)size, &raw);
        host_free(packed);
        if (result != AMIGA_RESOURCE_OK) { reason = amiga_resource_reason(result); goto fail; }
        if (raw.size != spec->unpacked_size) {
            amiga_buffer_free(&raw); reason = "not the supported Amiga edition's resource size"; goto fail;
        }
        if (spec->kind == PAMIGA_IMAGE) {
            result = amiga_image_decode(raw.data, raw.size, &entry->image);
            if (result == AMIGA_RESOURCE_OK &&
                (entry->image.width != spec->width || entry->image.height != spec->height)) result = AMIGA_RESOURCE_FORMAT;
        } else if (spec->kind == PAMIGA_FONT) {
            result = amiga_font_decode(raw.data, raw.size, &entry->font);
            if (result == AMIGA_RESOURCE_OK && entry->font.height != spec->height) result = AMIGA_RESOURCE_FORMAT;
        } else if (spec->kind == PAMIGA_PROGRAM) {
            unsigned h = 0u;
            /* Edition-specific hunk count: source mapping from game855.04.
               Validation is complete before any borrowed view is admitted. */
            if (raw.size >= 12u && raw.data[8] == 0u && raw.data[9] == 0u && raw.data[10] == 0u && raw.data[11] == 116u) {
                for (h = 0u; h < 116u; h++) {
                    result = amiga_hunk_view(raw.data, raw.size, h, &assets->hunk[h], &assets->hunk_size[h]);
                    /* BSS has no file bytes. The complete parse above still checks
                       its bounds; callers cannot obtain a fabricated zero page. */
                    if (result != AMIGA_RESOURCE_OK) break;
                }
            }
            if (h == 116u && assets->hunk[113] != NULL && assets->hunk_size[113] > 0x27c2u &&
                assets->hunk[57] != NULL && assets->hunk_size[57] >= 1214u + sizeof amiga_edition &&
                memcmp(assets->hunk[57] + 1214u, amiga_edition, sizeof amiga_edition) == 0) {
                entry->text = raw;
                memset(&raw, 0, sizeof raw);
                result = AMIGA_RESOURCE_OK;
            } else result = AMIGA_RESOURCE_FORMAT;
        } else {
            entry->text = raw;
            memset(&raw, 0, sizeof raw);
            result = AMIGA_RESOURCE_OK;
        }
        amiga_buffer_free(&raw);
        if (result != AMIGA_RESOURCE_OK) { reason = amiga_resource_reason(result); goto fail; }
    }
    return assets;
fail:
    if (error != NULL && error_size > 0u) (void)snprintf(error, error_size, "%s: %s", name, reason);
    pamiga_assets_close(assets);
    return NULL;
}
const AmigaImage *pamiga_assets_image(const PamigaAssets *assets, const char *name)
{
    int index;
    size_t length;
    char alternate[64];
    if (assets == NULL || name == NULL) return NULL;
    index = resource_index(name);
    length = strlen(name);
    if (index < 0 && length > 4u && length < sizeof alternate && equal_name(name + length - 4u, ".pic")) {
        memcpy(alternate, name, length + 1u);
        memcpy(alternate + length - 4u, ".pix", 5u);
        index = resource_index(alternate);
        if (index < 0) {
            memcpy(alternate + length - 4u, ".bbm", 5u);
            index = resource_index(alternate);
        }
    }
    return index >= 0 && pamiga_registry[index].kind == PAMIGA_IMAGE ? &assets->resource[index].image : NULL;
}
const AmigaFont *pamiga_assets_font(const PamigaAssets *assets, unsigned number)
{
    char name[] = "fonts/civ/0";
    int index;
    if (assets == NULL || number < 1u || number > 9u) return NULL;
    name[10] = (char)('0' + number);
    index = resource_index(name);
    return index >= 0 && pamiga_registry[index].kind == PAMIGA_FONT ? &assets->resource[index].font : NULL;
}
const uint8_t *pamiga_assets_text(const PamigaAssets *assets, const char *name, uint32_t *length)
{
    int index = resource_index(name);
    if (length != NULL) *length = 0u;
    if (assets == NULL || index < 0 || pamiga_registry[index].kind != PAMIGA_TEXT) return NULL;
    if (length != NULL) *length = assets->resource[index].text.size;
    return assets->resource[index].text.data;
}
int pamiga_assets_line(const PamigaAssets *assets, const char *name, unsigned line,
                      const uint8_t **text, uint32_t *length)
{
    uint32_t size, pos = 0u, end;
    const uint8_t *data = pamiga_assets_text(assets, name, &size);
    if (text != NULL) *text = NULL;
    if (length != NULL) *length = 0u;
    if (data == NULL) return 0;
    while (line > 0u && pos < size) { if (data[pos++] == '\n') line--; }
    if (line > 0u || pos >= size || data[pos] == 0x1au) return 0;
    end = pos;
    while (end < size && data[end] != '\n' && data[end] != 0x1au) end++;
    if (end > pos && data[end - 1u] == '\r') end--;
    if (text != NULL) *text = data + pos;
    if (length != NULL) *length = end - pos;
    return 1;
}
const uint8_t *pamiga_assets_hunk(const PamigaAssets *assets, unsigned index, uint32_t *length)
{
    if (length != NULL) *length = 0u;
    if (assets == NULL || index >= 256u) return NULL;
    if (length != NULL) *length = assets->hunk_size[index];
    return assets->hunk[index];
}
const uint8_t *pamiga_assets_string(const PamigaAssets *assets, unsigned hunk, uint32_t offset, uint32_t *length)
{
    uint32_t size, left;
    const uint8_t *data = pamiga_assets_hunk(assets, hunk, &size), *end;
    if (length != NULL) *length = 0u;
    if (data == NULL || offset >= size) return NULL;
    left = size - offset;
    if (left > 4096u) left = 4096u;
    end = (const uint8_t *)memchr(data + offset, 0, left);
    if (end == NULL) return NULL;
    if (length != NULL) *length = (uint32_t)(end - data - offset);
    return data + offset;
}
