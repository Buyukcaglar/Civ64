/*
 * test_ne.c - NE loader test (phase 1 gate): parse the data directory's civ.exe, dump the
 * segment table and every relocation record as JSON lines for tests/check_ne.py, then load
 * the data segments and check the DGROUP layout and the relocated far pointers.
 *
 * Usage: test_ne <civ.exe> <out.jsonl>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "headless/host_headless.h"

static NeFile g_ne;

static const char *kind_name(int k)
{
    switch (k) {
    case NE_RK_INTERNAL:
        return "internal";
    case NE_RK_ORDINAL:
        return "ordinal";
    case NE_RK_NAME:
        return "name";
    default:
        return "osfixup";
    }
}

int main(int argc, char **argv)
{
    uint8_t *data;
    uint32_t size;
    FILE *out;
    uint32_t n;
    int failures = 0;
    int rc;
    if (argc < 3) {
        fprintf(stderr, "usage: test_ne <civ.exe> <out.jsonl>\n");
        return 2;
    }
    if (hh_read_file(argv[1], &data, &size) != 0) {
        fprintf(stderr, "cannot read %s\n", argv[1]);
        return 2;
    }
    rc = ne_parse(&g_ne, data, size);
    if (rc != 0) {
        fprintf(stderr, "ne_parse failed: %d\n", rc);
        return 1;
    }
    out = fopen(argv[2], "w");
    if (out == NULL) {
        return 2;
    }
    fprintf(out, "{\"header\": {\"autodata\": %u, \"heap\": %u, \"stack\": %u, \"ip\": %u, \"cs\": %u, "
                 "\"sp\": %u, \"ss\": %u, \"nseg\": %u, \"nmod\": %u, \"module_name\": \"%s\"}}\n",
            g_ne.autodata, g_ne.heap, g_ne.stack, g_ne.ip, g_ne.cs, g_ne.sp, g_ne.ss, g_ne.nseg,
            g_ne.nmod, g_ne.module_name);
    for (n = 0; n < g_ne.nmod; n++) {
        fprintf(out, "{\"module\": %u, \"name\": \"%s\"}\n", n + 1, g_ne.modules[n]);
    }
    for (n = 1; n <= g_ne.nseg; n++) {
        const NeSegment *s = &g_ne.seg[n];
        fprintf(out, "{\"segment\": %u, \"selector\": \"%04X\", \"kind\": \"%s\", \"file_offset\": %u, "
                     "\"length\": %u, \"min_alloc\": %u, \"flags\": %u, \"relocations\": %u}\n",
                s->number, s->sel, (s->flags & NE_SEG_DATA) ? "data" : "code", s->file_offset,
                s->length, s->min_alloc, s->flags, s->nreloc);
    }
    for (n = 1; n <= g_ne.nseg; n++) {
        uint16_t k;
        for (k = 0; k < g_ne.seg[n].nreloc; k++) {
            NeReloc r;
            uint16_t locs[4096];
            int nl;
            int j;
            char target[64];
            ne_reloc(&g_ne, (uint16_t)n, k, &r);
            nl = ne_reloc_locations(&g_ne, &r, locs, 4096);
            if (r.kind == NE_RK_INTERNAL) {
                snprintf(target, sizeof target, "%04X:%04X", 0x1000u + 8u * (r.target_seg - 1u),
                         r.target_off);
            } else if (r.kind == NE_RK_ORDINAL) {
                snprintf(target, sizeof target, "%s.%u", g_ne.modules[r.module - 1], r.ordinal);
            } else if (r.kind == NE_RK_NAME) {
                char nm[40];
                ne_import_name(&g_ne, r.ordinal, nm, (int)sizeof nm);
                snprintf(target, sizeof target, "%s.%s", g_ne.modules[r.module - 1], nm);
            } else {
                snprintf(target, sizeof target, "osfixup%u", r.ordinal);
            }
            fprintf(out, "{\"seg\": %u, \"record_offset\": \"%04X\", \"type\": %u, \"kind\": \"%s\", "
                         "\"additive\": %s, \"target\": \"%s\", \"locations\": [",
                    n, r.offset, r.srctype, kind_name(r.kind), (r.flags & 4u) ? "true" : "false",
                    target);
            for (j = 0; j < nl; j++) {
                fprintf(out, "%s\"%04X\"", j ? ", " : "", locs[j]);
            }
            fprintf(out, "]}\n");
        }
    }
    for (n = 0; n < (uint32_t)g_ne.nres; n++) {
        const NeResource *r = &g_ne.res[n];
        fprintf(out, "{\"resource\": %u, \"type_id\": %u, \"type_name\": \"%s\", \"name_id\": %u, "
                     "\"name\": \"%s\", \"file_offset\": %u, \"length\": %u, \"flags\": %u}\n",
                n, r->type_id, r->type_name, r->name_id, r->name, r->offset, r->length, r->flags);
    }
    fclose(out);

    /* load and check the image layout */
    vm_init();
    rc = ne_load(&g_ne);
    if (rc != 0) {
        fprintf(stderr, "ne_load failed: %d\n", rc);
        return 1;
    }
    {
        VmSeg *dg = vm_seg(VM_SEL_DGROUP);
        VmSeg *s12d8 = vm_seg(0x12D8u);
        if (dg == NULL || dg->limit != 0xE4BFu) {
            fprintf(stderr, "DGROUP limit %X, expected E4BF\n", dg ? (unsigned)dg->limit : 0u);
            failures++;
        }
        if (s12d8 == NULL || s12d8->limit != 0x461Fu) {
            fprintf(stderr, "12D8 limit %X, expected 461F (C1 writes 4610..4615)\n",
                    s12d8 ? (unsigned)s12d8->limit : 0u);
            failures++;
        }
        /* every relocated far pointer of DGROUP now holds sel:off of its target */
        {
            uint16_t k;
            int checked = 0;
            for (k = 0; k < g_ne.seg[g_ne.autodata].nreloc; k++) {
                NeReloc r;
                uint16_t locs[64];
                int nl;
                int j;
                ne_reloc(&g_ne, g_ne.autodata, k, &r);
                nl = ne_reloc_locations(&g_ne, &r, locs, 64);
                for (j = 0; j < nl; j++) {
                    uint32_t v = mem_rd32(VM_PTR(VM_SEL_DGROUP, locs[j]));
                    uint32_t want = VM_PTR(0x1000u + 8u * (r.target_seg - 1u), r.target_off);
                    if (v != want) {
                        fprintf(stderr, "reloc at 1420:%04X = %08X, expected %08X\n", locs[j],
                                (unsigned)v, (unsigned)want);
                        failures++;
                    }
                    checked++;
                }
            }
            printf("relocated DGROUP far pointers checked: %d\n", checked);
        }
        /* an access just past a segment limit faults */
        {
            jmp_buf jb;
            hh_fault_jmp = &jb;
            hh_fault_count = 0;
            if (setjmp(jb) == 0) {
                (void)mem_rd8(VM_PTR(0x12D8u, 0x4620u));
            }
            hh_fault_jmp = NULL;
            if (hh_fault_count != 1 || hh_fault_kind != VM_FAULT_LIMIT) {
                fprintf(stderr, "expected a limit fault at 12D8:4620\n");
                failures++;
            }
            (void)mem_rd8(VM_PTR(0x12D8u, 0x4615u));   /* C1 bytes are inside the limit */
        }
    }
    vm_shutdown();
    printf("test_ne: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
