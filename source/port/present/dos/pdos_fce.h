/*
 * pdos_fce.h - extension FCE (docs/ext-FCE-record.md): Escape on the core's list, modal and name dialogs in the DOS
 * graphics.  A DOS-profile adapter rule (area C); the Windows graphics stay as the original under Windows 3.1.
 *
 * The core's list, modal and name dialog loops (RunListBoxDialog 1098:1BEE..1C1A, RunModalDialogLoop 1170:1FDA..
 * 200A, RunTextEntryDialog 10F0:014B..020D) hand every message to IsDialogMessage, without TranslateMessage.  Under
 * Windows 3.1 an Escape key press there becomes WM_COMMAND IDCANCEL (2), never the character (platform fact, the
 * Windows 3.1 SDK's description, which w16's IsDialogMessage follows: Q10, FIDELITY F29), and no game dialog has a
 * control 2 (resources.md), so Escape does nothing in the original and in the Windows graphics.  The dialogs'
 * subclass procedures, installed on the dialog windows themselves (1098:1BB0..1BBC, 1170:1FAC..1FB8), do cancel on
 * WM_CHAR 1Bh, which only a character posted to the dialog itself reaches: ListDialogSubclassProc 1098:1DA8 sets
 * the result -1, as Cancel or Exit (102) does at 1098:1E60; ModalDialogSubclassProc 1170:2079..20BB sets 0x66, as
 * Cancel (102); RunTextEntryDialog's own loop sends WM_COMMAND 102 (Go Back) for a WM_CHAR 1Bh it removes
 * (10F0:017F..01BD), which its loop acts on at the next message it removes for the dialog (10F0:01F9..020B).  The
 * DOS screens these dialogs stand for leave with Escape (the user's rule of 2026-10-16: "where DOS has a key for it
 * (e.g. Escape), that key does it"):
 *   Find City (dialog 131, ShowFindCityDialog 1068:004C): DOS's typed-name box returns 0 on Escape, no city
 *     (O23:0319, O23:0414; SCENES 10.4; DOS listing);
 *   the Civilopedia lists (dialog 130 through RunListBoxDialog, ShowCivilopediaSection 1068:0295): DOS's index
 *     O8:0000 leaves with Esc or x (SCENES-PLAY 7.13; DOS listing);
 *   the production list (dialog 140, ChooseCityProduction 1170:05CA): DOS's menu box returns -1 on Escape
 *     (R:1D05:0392) with the help flag 0 (R:1D05:0340 -> 0450), and R:0ADE:0421 then returns its table[0] (R:0ADE:
 *     1468..146C, 1495 -> 14E3), the city's production byte (R:0ADE:0447..0459, city record + 9; the field's name
 *     inferred from the Windows counterpart): the production unchanged, as dialog 140's Cancel returns its own
 *     table[0], the city's production (1170:1F02..1F0E; ChooseCityProduction's first entry, written from
 *     g_cities[].production).  DOS listing;
 *   the city name (dialog 137, PromptCityName 10F0:0000 for a new city or City > Rename City): DOS's name box
 *     O23:0414 returns 0 on Escape (O23:0565..056B), and O23:0000 then keeps the name (no copy, O23:0096..009A);
 *     a new city is not founded (O20:00EC..00FB returns -1), a renamed city keeps its name (R:0D12:0045's call),
 *     as Go Back's 0 in the Windows graphics (PromptCityName 10F0:002F..0033 copies only on 1; FoundCity's call
 *     1040:00FF..0107; the city screen's Rename 1030:5F63).  DOS listing.  DOS asks again when the text is empty
 *     (O23:008F..0093, after Escape too); here Escape is Go Back, which does not.
 * pdos_fce_dialog names the dialog: the active window when it is one of these dialogs (by its controls, below),
 * shown and enabled, without a control 2.  The filter stage (pdos_adapt.c's key_down, rule I1) turns a new Escape
 * press without Alt or Ctrl held on such a dialog into one host character 1Bh marked PI_CHAR_TO_DIALOG with the
 * dialog's window in x (input.h), which host_sync.c posts as input for that dialog (w16_dlg_post_char); it
 * consumes the press's repeats and passes its release to the core, as the release of a key whose press closed a
 * dialog (and the next message RunTextEntryDialog's loop waits for).  The dialogs by their controls (resources.md;
 * Win16 class names):
 *   131: BUTTON 101, BUTTON 102, a shown LISTBOX 103 (the template's), STATIC 106;
 *   130 with its list: BUTTON 101, BUTTON 102, a shown LISTBOX 103 (RunListBoxDialog's CreateWindow 1098:1AB5);
 *   140: BUTTON 101, BUTTON 102, BUTTON 103, a shown LISTBOX 104, STATIC 106;
 *   137: BUTTON 101, BUTTON 102, a shown EDIT 103, STATIC 104.
 * No other window of the core has a LISTBOX: 131 and 140 are the only templates with one, and RunListBoxDialog's is
 * the only one created at run time; RunListBoxDialog has two callers, with 131 (1068:0183) and 130 (1068:0544).
 * 137 is the only template with an EDIT; the setup name pages' EDIT (RunTextInputDialog 1220:1813) has id 450
 * (0x1C2) in dialog 144 (OK 101, Go Back 102, RandomUser 103 and 104), which is never named.
 * While a Civilopedia list shows an entry (OnCivilopediaListSelect 1068:056E; the list hidden at 1098:1C75) the
 * list is not shown and Escape passes, as before.  Read only through w16q_* (O4); nothing here posts.
 */
#ifndef PDOS_FCE_H
#define PDOS_FCE_H

#include <stdint.h>

/* the filter stage's mark on that character: input.h's PI_CHAR_TO_DIALOG, which input.c checks this equals (a
 * present/dos file may not include input.h: gen/dos/registry.py's include rule) */
#define PDOS_CHAR_TO_DIALOG 0x0001u

/* the dialog an Escape press cancels in the DOS graphics: its window, 0 none (always 0 without CIV_OBSERVER) */
uint16_t pdos_fce_dialog(void);

#endif /* PDOS_FCE_H */
