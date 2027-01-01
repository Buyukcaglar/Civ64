/*
 * dos.c - the virtual DOS (see dos.h, DESIGN.md section 5.4).  Portable C.
 * The time query (AH 2Ch) is a clock query: it first presents pending screen output
 * (w16_present, throttled, read-only; prompt 5.5 "Presentation").
 */
#include <string.h>

#include "dos.h"
#include "host.h"
#include "w16_int.h"
#include "w16_obs.h"

typedef struct DosFile {
    uint8_t used;
    uint8_t device;        /* handles 0..4: character devices (CON, CON, CON, AUX, PRN) */
    uint8_t mode;          /* 0 read, 1 write, 2 read/write */
    uint8_t written;
    int fid;               /* host file id */
} DosFile;

static DosFile g_h[DOS_MAX_HANDLES];
static uint8_t g_drive;
static uint8_t g_in_root;  /* 1: current directory is \, 0: \CIV */

void dos_init(void)
{
    uint32_t i;
    dos_shutdown();
    for (i = 0; i < 5u; i++) {
        g_h[i].used = 1u;
        g_h[i].device = 1u;
        g_h[i].mode = 2u;
        g_h[i].fid = -1;
    }
    g_drive = (uint8_t)DOS_DRIVE;
    g_in_root = 0u;
}

void dos_shutdown(void)
{
    uint32_t i;
    for (i = 0; i < DOS_MAX_HANDLES; i++) {
        if (g_h[i].used && !g_h[i].device && g_h[i].fid >= 0) {
            (void)host_file_close(g_h[i].fid);
        }
        memset(&g_h[i], 0, sizeof g_h[i]);
    }
}

/* ---- path resolution -------------------------------------------------------------------------- */

static int bad_char(uint8_t c)
{
    return c < 0x20u || c == '"' || c == '*' || c == '+' || c == ',' || c == ';' || c == '<' ||
           c == '=' || c == '>' || c == '?' || c == '[' || c == ']' || c == '|';
}

/* one path component in 8.3 form: name up to 8, extension up to 3 (DOS truncates); returns
 * 0, or DOSERR_NOT_FOUND for an invalid character */
static int component83(const uint8_t *s, uint32_t n, char *out)
{
    uint32_t i = 0;
    uint32_t k = 0;
    uint32_t e = 0;
    int in_ext = 0;
    for (i = 0; i < n; i++) {
        uint8_t c = s[i];
        if (bad_char(c)) {
            return DOSERR_NOT_FOUND;
        }
        if (c >= 'a' && c <= 'z') {
            c = (uint8_t)(c - 0x20u);
        }
        if (c == '.') {
            if (in_ext) {
                return DOSERR_NOT_FOUND;
            }
            in_ext = 1;
            continue;
        }
        if (!in_ext) {
            if (k < 8u) {
                out[k++] = (char)c;
            }
        } else if (e < 3u) {
            if (e == 0u) {
                out[k++] = '.';
            }
            out[k++] = (char)c;
            e++;
        }
    }
    out[k] = '\0';
    return 0;
}

/* Resolve an ASCIIZ VM path.  Result: *kind = 0 for a file in \CIV (name set), 1 for the
 * directory \CIV, 2 for the root \.  Returns a DOS error or 0. */
static int resolve(vptr_t path, char *name, uint32_t name_size, int *kind)
{
    uint8_t s[130];
    uint32_t n = 0;
    uint32_t i;
    char comp[4][13];
    int depth;
    int trailing = 0;
    while (n < 128u) {
        s[n] = mem_rd8(fp_add(path, n));
        if (s[n] == 0u) {
            break;
        }
        n++;
    }
    s[n] = 0u;
    i = 0;
    if (n >= 2u && s[1] == ':') {
        uint8_t d = s[0];
        if (d >= 'a' && d <= 'z') {
            d = (uint8_t)(d - 0x20u);
        }
        if (d != (uint8_t)('A' + DOS_DRIVE)) {
            return DOSERR_PATH;
        }
        i = 2u;
    }
    /* starting directory */
    if (i < n && (s[i] == '\\' || s[i] == '/')) {
        depth = 0;
        i++;
    } else if (g_in_root) {
        depth = 0;
    } else {
        strcpy(comp[0], "CIV");
        depth = 1;
    }
    while (i < n) {
        uint32_t j = i;
        char c83[13];
        int err;
        while (j < n && s[j] != '\\' && s[j] != '/') {
            j++;
        }
        if (j == i) {
            return DOSERR_PATH;         /* empty component */
        }
        if (j - i == 1u && s[i] == '.') {
            /* the same directory */
        } else if (j - i == 2u && s[i] == '.' && s[i + 1u] == '.') {
            if (depth > 0) {
                depth--;
            }
        } else {
            err = component83(&s[i], j - i, c83);
            if (err) {
                return err;
            }
            if (depth >= 4) {
                return DOSERR_PATH;
            }
            strcpy(comp[depth], c83);
            depth++;
        }
        if (j < n) {
            i = j + 1u;
            trailing = (i == n);
        } else {
            i = j;
        }
    }
    if (depth == 0) {
        *kind = 2;                      /* the root */
        return 0;
    }
    if (strcmp(comp[0], "CIV") != 0) {
        return (depth == 1 && !trailing) ? DOSERR_NOT_FOUND : DOSERR_PATH;
    }
    if (depth == 1) {
        *kind = 1;                      /* the directory CIV itself */
        return 0;
    }
    if (depth != 2 || trailing) {
        return DOSERR_PATH;
    }
    if (strlen(comp[1]) + 1u > name_size) {
        return DOSERR_PATH;
    }
    strcpy(name, comp[1]);
    *kind = 0;
    return 0;
}

int dos_canonical(vptr_t path, char *name, uint32_t name_size)
{
    int kind = 0;
    int err = resolve(path, name, name_size, &kind);
    if (err == 0 && kind != 0) {
        err = DOSERR_ACCESS;
    }
    return err;
}

int dos_handle_is_file(uint16_t h)
{
    return h < DOS_MAX_HANDLES && g_h[h].used && !g_h[h].device;
}

/* ---- services --------------------------------------------------------------------------------- */

static void fail(DosRegs *r, int err)
{
    r->ax = (uint16_t)err;
    r->cf = 1u;
}

static int new_handle(void)
{
    uint32_t i;
    for (i = 0; i < DOS_MAX_HANDLES; i++) {
        if (!g_h[i].used) {
            return (int)i;
        }
    }
    return -1;
}

static void open_file(DosRegs *r, int create)
{
    char name[13];
    int kind = 0;
    int err = resolve(VM_PTR(r->ds, r->dx), name, sizeof name, &kind);
    int h;
    int fid;
    uint8_t mode = create ? 2u : (uint8_t)(r->ax & 7u);
    if (err) {
        fail(r, err);
        return;
    }
    if (kind != 0) {
        fail(r, DOSERR_ACCESS);
        return;
    }
    if (mode > 2u) {
        fail(r, DOSERR_ACCESS_CODE);
        return;
    }
    h = new_handle();
    if (h < 0) {
        fail(r, DOSERR_TOO_MANY);
        return;
    }
    fid = host_file_open(name, mode == 0u ? HOST_OPEN_READ : mode == 1u ? HOST_OPEN_WRITE : HOST_OPEN_RW,
                         create, create);
    if (fid < 0) {
        fail(r, (create || host_file_exists(name)) ? DOSERR_ACCESS : DOSERR_NOT_FOUND);
        return;
    }
    g_h[h].used = 1u;
    g_h[h].device = 0u;
    g_h[h].mode = mode;
    g_h[h].written = 0u;
    g_h[h].fid = fid;
    r->ax = (uint16_t)h;
    r->cf = 0u;
}

static DosFile *handle(DosRegs *r)
{
    if (r->bx >= DOS_MAX_HANDLES || !g_h[r->bx].used) {
        fail(r, DOSERR_HANDLE);
        return NULL;
    }
    return &g_h[r->bx];
}

static void rw(DosRegs *r, int write)
{
    DosFile *f = handle(r);
    uint8_t buf[4096];
    uint32_t done = 0;
    uint32_t total = r->cx;
    vptr_t p = VM_PTR(r->ds, r->dx);
    if (f == NULL) {
        return;
    }
    if (f->device) {
        r->ax = write ? r->cx : 0u;     /* devices: output discarded, input at end of file */
        r->cf = 0u;
        return;
    }
    if (write ? f->mode == 0u : f->mode == 1u) {
        fail(r, DOSERR_ACCESS);
        return;
    }
    if (write && total == 0u) {
        (void)host_file_truncate(f->fid);
        f->written = 1u;
        r->ax = 0u;
        r->cf = 0u;
        return;
    }
    while (done < total) {
        uint32_t chunk = total - done;
        int32_t got;
        if (chunk > sizeof buf) {
            chunk = sizeof buf;
        }
        if (write) {
            mem_read_bytes(fp_add(p, done), buf, chunk);
            got = host_file_write(f->fid, buf, chunk);
            f->written = 1u;
        } else {
            got = host_file_read(f->fid, buf, chunk);
            if (got > 0) {
                mem_write_bytes(fp_add(p, done), buf, (uint32_t)got);
            }
        }
        if (got < 0) {
            if (done == 0u) {
                fail(r, DOSERR_ACCESS);
                return;
            }
            break;
        }
        done += (uint32_t)got;
        if ((uint32_t)got < chunk) {
            break;
        }
    }
    r->ax = (uint16_t)done;
    r->cf = 0u;
}

void dos_int21(DosRegs *r)
{
    uint8_t ah = (uint8_t)(r->ax >> 8);
    switch (ah) {
    case 0x0Eu: /* select drive: DL; AL = number of drives */
        if ((uint8_t)r->dx == DOS_DRIVE) {
            g_drive = (uint8_t)r->dx;
        }
        r->ax = (uint16_t)((r->ax & 0xFF00u) | DOS_NDRIVES);
        r->cf = 0u;
        break;
    case 0x19u: /* current drive */
        r->ax = (uint16_t)((r->ax & 0xFF00u) | g_drive);
        r->cf = 0u;
        break;
    case 0x2Au: { /* date: CX year, DH month, DL day, AL day of week */
        HostDateTime t;
        host_local_datetime(&t);
        r->cx = t.year;
        r->dx = (uint16_t)(((uint16_t)t.month << 8) | t.day);
        r->ax = (uint16_t)((r->ax & 0xFF00u) | t.dow);
        r->cf = 0u;
        break;
    }
    case 0x2Cu: { /* time: CH hour, CL minute, DH second, DL hundredths */
        HostDateTime t;
        w16_present(0);
        W16_TICK();
        host_local_datetime(&t);
        r->cx = (uint16_t)(((uint16_t)t.hour << 8) | t.minute);
        r->dx = (uint16_t)(((uint16_t)t.second << 8) | t.hundredths);
        r->cf = 0u;
        break;
    }
    case 0x30u: /* version: 5.0 (platform fact, inferred: DOS 5 under Windows 3.1) */
        r->ax = 0x0005u;
        r->bx = 0xFF00u;
        r->cx = 0u;
        r->cf = 0u;
        break;
    case 0x36u: /* free space: AX sectors/cluster, BX free clusters, CX bytes/sector, DX total */
        if ((uint8_t)r->dx == 0u || (uint8_t)r->dx == DOS_DRIVE + 1u) {
            r->ax = 8u;
            r->bx = 0x7FFFu;
            r->cx = 512u;
            r->dx = 0xFFF0u;
        } else {
            r->ax = 0xFFFFu;
        }
        r->cf = 0u;
        break;
    case 0x3Bu: { /* chdir */
        char name[13];
        int kind = 0;
        int err = resolve(VM_PTR(r->ds, r->dx), name, sizeof name, &kind);
        if (err == 0 && kind == 0) {
            err = DOSERR_PATH;
        }
        if (err) {
            fail(r, err == DOSERR_NOT_FOUND ? DOSERR_PATH : err);
        } else {
            g_in_root = (uint8_t)(kind == 2);
            r->cf = 0u;
        }
        break;
    }
    case 0x3Cu: /* create / truncate */
        open_file(r, 1);
        break;
    case 0x3Du: /* open */
        open_file(r, 0);
        break;
    case 0x3Eu: { /* close */
        DosFile *f = handle(r);
        if (f != NULL) {
            if (!f->device && f->fid >= 0) {
                (void)host_file_close(f->fid);
            }
            memset(f, 0, sizeof *f);
            r->cf = 0u;
        }
        break;
    }
    case 0x3Fu: /* read */
        rw(r, 0);
        break;
    case 0x40u: /* write (CX = 0: truncate at the position) */
        rw(r, 1);
        break;
    case 0x41u: { /* delete */
        char name[13];
        int kind = 0;
        int err = resolve(VM_PTR(r->ds, r->dx), name, sizeof name, &kind);
        if (err == 0 && kind != 0) {
            err = DOSERR_ACCESS;
        }
        if (err == 0 && host_file_delete(name) != 0) {
            err = host_file_exists(name) ? DOSERR_ACCESS : DOSERR_NOT_FOUND;
        }
        if (err) {
            fail(r, err);
        } else {
            r->cf = 0u;
        }
        break;
    }
    case 0x42u: { /* seek: AL whence, CX:DX offset -> DX:AX */
        DosFile *f = handle(r);
        uint8_t whence = (uint8_t)r->ax;
        int32_t pos;
        if (f == NULL) {
            break;
        }
        if (whence > 2u) {
            fail(r, DOSERR_FUNCTION);
            break;
        }
        if (f->device) {
            pos = 0;
        } else {
            pos = host_file_seek(f->fid, vm_s32(((uint32_t)r->cx << 16) | r->dx), whence);
            if (pos < 0) {
                fail(r, DOSERR_FUNCTION);
                break;
            }
        }
        r->ax = (uint16_t)((uint32_t)pos & 0xFFFFu);
        r->dx = (uint16_t)((uint32_t)pos >> 16);
        r->cf = 0u;
        break;
    }
    case 0x43u: { /* attributes: AL 0 get (CX), 1 set */
        char name[13];
        int kind = 0;
        int err = resolve(VM_PTR(r->ds, r->dx), name, sizeof name, &kind);
        if (err == 0 && kind == 0 && !host_file_exists(name)) {
            err = DOSERR_NOT_FOUND;
        }
        if (err) {
            fail(r, err);
        } else {
            if ((uint8_t)r->ax == 0u) {
                r->cx = (kind == 0) ? 0x20u : 0x10u;   /* archive / directory */
            }
            r->cf = 0u;
        }
        break;
    }
    case 0x44u: { /* IOCTL: AL 0 get device information (DX) */
        DosFile *f;
        if ((uint8_t)r->ax > 1u) {
            fail(r, DOSERR_FUNCTION);
            break;
        }
        f = handle(r);
        if (f == NULL) {
            break;
        }
        if ((uint8_t)r->ax == 0u) {
            if (f->device) {
                r->dx = (r->bx < 3u) ? 0x80D3u : 0x80C0u;   /* CON / AUX, PRN (inferred) */
            } else {
                r->dx = (uint16_t)(DOS_DRIVE | (f->written ? 0u : 0x40u));
            }
            r->ax = r->dx;
        }
        r->cf = 0u;
        break;
    }
    case 0x47u: { /* current directory of drive DL (0 = default) into DS:SI, no leading '\' */
        uint8_t d = (uint8_t)r->dx;
        if (d != 0u && d != DOS_DRIVE + 1u) {
            fail(r, DOSERR_DRIVE);
            break;
        }
        if (g_in_root) {
            mem_wr8(VM_PTR(r->ds, r->si), 0u);
        } else {
            mem_write_bytes(VM_PTR(r->ds, r->si), "CIV", 4u);
        }
        r->ax = 0x0100u;
        r->cf = 0u;
        break;
    }
    case 0x4Cu: /* terminate with AL */
        host_exit((uint8_t)r->ax);
        break;
    default:
        vm_fault(VM_FAULT_INTERNAL, (uint32_t)r->ax, "INT 21h function not emulated");
        fail(r, DOSERR_FUNCTION);
        break;
    }
}

/* INT 1Ah service 00h.  Platform fact (inferred; general PC knowledge): the BIOS timer counts
 * 0x1800B0 ticks per day (8254 at 1193180/65536 Hz) and AL reports a passed midnight; the
 * virtual machine never passes midnight between reads, so AL is 0. */
void dos_int1a(DosRegs *r)
{
    HostDateTime t;
    uint32_t cs;
    uint32_t ticks;
    if ((r->ax >> 8) != 0u) {
        vm_fault(VM_FAULT_INTERNAL, (uint32_t)r->ax, "INT 1Ah service not emulated");
    }
    host_local_datetime(&t);
    cs = (((uint32_t)t.hour * 60u + t.minute) * 60u + t.second) * 100u + t.hundredths;
    ticks = (uint32_t)(((uint64_t)cs * 0x1800B0u) / 8640000u);
    r->cx = (uint16_t)(ticks >> 16);
    r->dx = (uint16_t)(ticks & 0xFFFFu);
    r->ax = (uint16_t)(r->ax & 0xFF00u);
}
