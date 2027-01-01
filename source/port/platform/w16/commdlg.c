/*
 * commdlg.c - COMMDLG of the Win16 emulation (prompt 5.5 "Common dialogs"; portable C):
 * GetOpenFileName, GetSaveFileName and CommDlgExtendedError.
 *
 * The game passes the 72-byte Win16 OPENFILENAME (ChooseFileToOpen 1130:0075, fields set at
 * 1130:00B8..00FD, Flags 0x180C; ChooseFileToSave 1130:0194, Flags 0x806 set at 1130:022D,
 * lpstrInitialDir = g_lastSaveDir 1420:B0AA; both lStructSize 0x48 and nMaxFile 0x80).  The
 * structure is read field by field.  The back end chooses a name in the data directory
 * (host_choose_file: the headless harness answers from its --file-answer queue, the win32 back
 * end from its own dialog in phase 4); \CIV is the only directory of the virtual drive (dos.h),
 * so lpstrInitialDir is not consulted.  lpstrFile receives the virtual DOS path C:\CIV\NAME.EXT
 * (at most 19 characters, well inside 127) with nFileOffset and nFileExtension; lpstrFileTitle,
 * when the game gives one, receives NAME.EXT.
 *
 * Recorded rules (platform facts (inferred) from the Windows 3.1 SDK's description of the common
 * dialogs, not verified here; FIDELITY: the dialog's appearance is the back end's):
 *  - lStructSize other than 0x48: FALSE with CDERR_STRUCTSIZE (0x0001).  The hook and template
 *    flags (OFN_ENABLEHOOK 0x20, OFN_ENABLETEMPLATE 0x40, OFN_ENABLETEMPLATEHANDLE 0x80) are not
 *    supported: the game sets none of them, so a request for them faults.
 *  - Cancel: FALSE, CommDlgExtendedError 0.
 *  - The chosen name is validated as a DOS 8.3 name and upper-cased (DOS names are upper case);
 *    a name without an extension receives lpstrDefExt (when given).  An invalid name, a name
 *    that does not exist under OFN_FILEMUSTEXIST (0x1000), and an existing name whose
 *    overwrite the user declines under OFN_OVERWRITEPROMPT (0x0002) keep the dialog open: the
 *    back end is asked again (the Windows dialog stays open with a message).
 *  - lpstrFile shorter than the path: FALSE with FNERR_BUFFERTOOSMALL (0x3003), the first word
 *    of lpstrFile receiving the size the path needs.
 *  - nFilterIndex stays as the game set it (the single filter the game offers is chosen).
 *  - The modal loop: the headless choice takes no virtual time, so no WM_TIMER is delivered
 *    while it is "open"; under Windows the emulated timers keep running during the dialog
 *    (prompt 5.5), which the win32 back end provides in phase 4 (FIDELITY entry).
 *  - Extension TLD: before the back end is asked, the output the game drew since the last present
 *    is shown (w16_present_view, gdi_pal.c): under Windows 3.1 it was on the screen before the
 *    dialog's modal loop began, and that loop's own pumps would present it here; the back end's
 *    dialog blocks the game thread before any pump.  The title's Load drew the whole title picture
 *    back (RedrawSequenceWindow 11E0:07D7) after the menu box's erase; without this the dialog
 *    stood over the half-erased box.  The core frame trace is unchanged.
 */
#include <string.h>

#include "host.h"
#include "vm.h"
#include "w16_api.h"

#define OFN_SIZE 0x48u
#define OFN_OVERWRITEPROMPT 0x00000002u
#define OFN_HOOK_TEMPLATE 0x000000E0u      /* ENABLEHOOK | ENABLETEMPLATE | ENABLETEMPLATEHANDLE */
#define OFN_FILEMUSTEXIST 0x00001000u

#define CDERR_STRUCTSIZE 0x0001u
#define FNERR_BUFFERTOOSMALL 0x3003u

#define DOS_PREFIX "C:\\CIV\\"            /* dos.h: the data directory on drive C: */

static uint32_t g_ext_error;

static void read_cstr(vptr_t p, char *buf, uint32_t size)
{
    uint32_t i;
    buf[0] = '\0';
    if (p == 0u) {
        return;
    }
    for (i = 0u; i + 1u < size; i++) {
        buf[i] = (char)mem_rd8(fp_add(p, i));
        if (buf[i] == '\0') {
            return;
        }
    }
    buf[i] = '\0';
}

static int dos_char(char c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        return 1;
    }
    return c != '\0' && strchr("$%'-_@~`!(){}^#&", c) != NULL;
}

/* name -> NAME.EXT (upper case, defext added when there is no extension); 0 if not 8.3 */
static int canonical_name(const char *in, const char *defext, char out[13])
{
    uint32_t n = 0u;
    uint32_t e;
    uint32_t i;
    const char *dot = strchr(in, '.');
    const char *ext;
    uint32_t base = dot != NULL ? (uint32_t)(dot - in) : (uint32_t)strlen(in);
    if (base == 0u || base > 8u) {
        return 0;
    }
    for (i = 0u; i < base; i++) {
        if (!dos_char(in[i])) {
            return 0;
        }
        out[n++] = (char)((in[i] >= 'a' && in[i] <= 'z') ? in[i] - 'a' + 'A' : in[i]);
    }
    ext = dot != NULL ? dot + 1 : defext;          /* no extension typed: the default one */
    if (ext != NULL && ext[0] != '\0') {           /* "NAME." has no extension */
        out[n++] = '.';
        for (e = 0u; ext[e] != '\0'; e++) {
            if (e >= 3u || !dos_char(ext[e])) {
                return 0;
            }
            out[n++] = (char)((ext[e] >= 'a' && ext[e] <= 'z') ? ext[e] - 'a' + 'A' : ext[e]);
        }
    }
    out[n] = '\0';
    return 1;
}

static int16_t file_dialog(vptr_t lpofn, int save)
{
    char title[128];
    char defext[8];
    char name[13];
    char path[32];
    uint32_t flags;
    uint32_t max_file;
    vptr_t file;
    vptr_t file_title;
    uint32_t len;
    g_ext_error = 0u;
    if (mem_rd32(lpofn) != OFN_SIZE) {
        g_ext_error = CDERR_STRUCTSIZE;
        return 0;
    }
    flags = mem_rd32(fp_add(lpofn, 48u));
    if ((flags & OFN_HOOK_TEMPLATE) != 0u) {
        vm_fault(VM_FAULT_INTERNAL, flags, "COMMDLG: hook or template dialogs are not supported");
        return 0;
    }
    file = mem_rd32(fp_add(lpofn, 24u));
    max_file = mem_rd32(fp_add(lpofn, 28u));
    file_title = mem_rd32(fp_add(lpofn, 32u));
    read_cstr(mem_rd32(fp_add(lpofn, 44u)), title, sizeof title);
    read_cstr(mem_rd32(fp_add(lpofn, 56u)), defext, sizeof defext);
    w16_present_view();                        /* extension TLD: the game's picture behind the dialog */
    for (;;) {
        char answer[13];
        memset(answer, 0, sizeof answer);
        if (!host_choose_file(save, title, defext, answer)) {
            host_log(save ? "COMMDLG GetSaveFileName: cancelled"
                          : "COMMDLG GetOpenFileName: cancelled");
            return 0;
        }
        answer[12] = '\0';
        if (!canonical_name(answer, defext, name)) {
            host_log("COMMDLG: the chosen name is not a DOS 8.3 name; asking again");
            continue;
        }
        if (!save && (flags & OFN_FILEMUSTEXIST) != 0u && !host_file_exists(name)) {
            host_log("COMMDLG GetOpenFileName: the chosen file does not exist; asking again");
            continue;
        }
        if (save && (flags & OFN_OVERWRITEPROMPT) != 0u && host_file_exists(name) &&
            !host_confirm_overwrite(name)) {
            continue;
        }
        break;
    }
    strcpy(path, DOS_PREFIX);
    strcat(path, name);
    len = (uint32_t)strlen(path);
    if (file == 0u || max_file < len + 1u) {
        if (file != 0u && max_file >= 2u) {
            mem_wr16(file, (uint16_t)(len + 1u));
        }
        g_ext_error = FNERR_BUFFERTOOSMALL;
        return 0;
    }
    mem_write_bytes(file, path, len + 1u);
    mem_wr16(fp_add(lpofn, 52u), (uint16_t)strlen(DOS_PREFIX));             /* nFileOffset */
    {
        const char *dot = strchr(name, '.');
        uint32_t ext = dot != NULL ? (uint32_t)strlen(DOS_PREFIX) + (uint32_t)(dot - name) + 1u
                                   : len;
        mem_wr16(fp_add(lpofn, 54u), (uint16_t)ext);                        /* nFileExtension */
    }
    if (file_title != 0u) {
        uint32_t max_title = mem_rd32(fp_add(lpofn, 36u));
        uint32_t n = (uint32_t)strlen(name);
        if (max_title >= n + 1u) {
            mem_write_bytes(file_title, name, n + 1u);
        }
    }
    host_log(save ? "COMMDLG GetSaveFileName: chosen" : "COMMDLG GetOpenFileName: chosen");
    host_log(path);
    return 1;
}

int16_t w16_GetOpenFileName(vptr_t lpofn)
{
    return file_dialog(lpofn, 0);
}

int16_t w16_GetSaveFileName(vptr_t lpofn)
{
    return file_dialog(lpofn, 1);
}

uint32_t w16_CommDlgExtendedError(void)
{
    return g_ext_error;
}
