# Bounded native integration checks

From Windows, run `run.cmd NEW_OUTPUT_DIRECTORY`. The output directory must
not already exist. MSVC and the project's existing `C:\Python314\python.exe`
are used; no installation or game resource is needed.

`text.c` links the complete common-modal implementation with the established
controlled query/font fixture. It checks narrow wrapping, contained
Advice/Error text, Help overflow refusal,
complete long choices and refusal of unsupported partial titles/choices in
both native namespaces. It does not execute the older fixture's renamed main.
The local warning4459 suppression only permits the fixture global named EDIT
to coexist with production locals in this single translation unit.

`clock.c` links both complete native clock bridges. `prepare-policy.py` extracts
the three exact clock-policy functions from current `present.c`; host/VM times
are controlled. Tests cover live versus headless time, pause behavior and PAL
ticks. Real host pauses, desktop cadence and original timing remain unproved.

These are nonvisual component checks, separate from game/VM/host sessions and
the user's visual acceptance. The 2026-10-28 audit stage additionally retains
whole-profile clock-origin witnesses, frozen failure reproductions, existing
dialog/menu fixtures and sanitizer evidence.

`hidden-note.c` reproduces the first Chieftain advice dialog's actual hidden
construction sequence: its parent remains active during body preparation.
The actual modal TU must bind that body to its created note, retain nested
source scopes, invalidate reused HWND bindings and deliver the real OK click.
The separate briefing-advice fix stage retains the full profile reproduction
and the unsupported-native-note fallback check.

The fixture now includes DIALOG135's actual passive RandomUser102/103 paint
targets, with negative cases for unknown ids, interactive styles and nonempty
custom text. Pass a prepared local Win16 executable as `run.cmd`'s optional
second argument to parse that NE template read-only and generate the control
queries from it. The default metadata-only fixture needs no game resources.

Note classification uses the three actual semantic callers, including HLP for
both advice and Help. Cases include their different frames/captions, native
Error pens, unknown caller/prefix fallback, fresh keys, outside mouse presses,
and physical repeat/release ownership. Nested body scopes remain distinct.

`run-windows-note.cmd NEW_OUTPUT GAMEDATA PRODUCT_PORTABLE_RSP` links
`windows-note-reflow.c` against a freshly compiled product's portable objects.
It executes the actual translated note routine with real local Win16 resources
and fonts. Eight advice/help/error topics retain every body pixel through three
background moves/resizes and message dispatch. The palette, background window,
text tokens and dismissal timing are controlled; this is an isolated runtime
reproduction, separate from live game entry, Windows UI and original execution.

`run-entry-layout.cmd NEW_OUTPUT_DIRECTORY [PRESENT_SOURCE]` extracts complete
current presentation-layout functions and checks retained-startup scale/aspect,
same-size cache invalidation, native gameplay density and unchanged Windows/DOS
density. The optional source path supports a frozen earlier implementation for
failure reproduction. No desktop/game is initialized by this runner.

`run-title.cmd NEW_OUTPUT_DIRECTORY [AMIGA_DIRECTORY] [ATARI_DIRECTORY]` runs
`title.c` against actual local resource stores and the complete real decoder,
intro, canvas, menu/font and dissolve implementations. It compares all64000
indexed canvas pixels against each edition's source-backed logo rectangle for
skip, title/menu, partial reveal, dissolve and hidden/long-stall completion.
Default data folders are the local Amiga intake and recovered Atari store.
Files are opened read-only; no game, observer or host window is initialized.

The display review of 2026-10-28 adds these focused entry points:

- `run-note-source.cmd NEW_OUTPUT AMIGA_DIRECTORY ATARI_DIRECTORY` measures
  and renders the recovered Help/Error text with the actual native fonts.
  Equivalent native caret breaks are retained; differing core text keeps its
  wording and uses bounded paging. `run.cmd` also checks that queued fresh
  input cannot skip an undrawn page or submit OK before the final page.
- `run-initial-map-view.cmd NEW_OUTPUT [PMAP_SOURCE]` exercises the complete
  map observer, actual snapshot copier and reader at the exact settled WinMain
  first-turn callsite. It covers invalid-window/query/lock/state refusals,
  existing-view preservation, unchanged human/foreign/unexplored visibility
  bits and the initial viewer-mask lifecycle across redraws and resizing.
- `run-display-matrix.cmd NEW_OUTPUT [PRESENT_SOURCE]` covers four graphics
  profiles, both density settings, both base scaling policies, both filters,
  four aspect masks, seventeen client sizes and four scene origins. It uses
  complete current layout functions with controlled profile state, actual
  scaler/input transforms and a bounded CRT raster subset. Outside 1:1 it
  also checks that the native play page follows the window like DOS
  (docs/native-follow-window-20261029.md).
- `run-canvas-origin.cmd NEW_OUTPUT` checks startup-origin propagation through
  actual canvas copies, snapshots and nested overlays, and clearing when an
  independent full page replaces the background, in both native namespaces.
- `run-initial-settler.cmd NEW_OUTPUT AMIGA_DIRECTORY ATARI_DIRECTORY` uses
  actual native resources, the complete play/map/fog renderers and shared map
  semantics. Seven human civilizations at four viewport sizes cover initial
  zero-viewer rendering, actual settler pixels, partial fog, resizing, source
  immutability and authoritative viewer/mode exclusions. The observer queries
  and world are controlled fixtures; this does not execute a live game.

These checks do not constitute full gameplay, native desktop, fullscreen,
monitor/DPI, or original hardware visual/timing acceptance. The matrix's
windowless coverage is geometry for an already composed canvas; actual window
composition is covered separately by `tests/test_wl.c`.

The dialog-position review adds these entry points:

- `run-canvas-placement.cmd NEW_OUTPUT` checks signed page origins, complete
  parent preservation, clipping, inverse input, scene provenance and shared
  DOS-equivalent placement rules in both native namespaces. Core windows and
  screen dimensions are controlled fixtures.
- `run-modal-placement.cmd NEW_OUTPUT [MODAL_SOURCE]` checks actual common
  dialog drawing and hits across fixed/expanded parents and moved/edge windows,
  including Advice, Error, Help, MenuZ with portrait, generic forms, Find City,
  message boxes, unit stacks and city names. The optional source supports a
  frozen-before failure reproduction.
- `run-modal-input.cmd NEW_OUTPUT` runs the complete existing native modal
  input fixture, including 31-byte names, caret selection, physical release
  ownership, nested closing and clean-frame reuse, in both namespaces.
- `run-specialized-placement.cmd NEW_OUTPUT AMIGA_DIRECTORY ATARI_DIRECTORY`
  checks complete specialized draw functions with real native assets and the
  shared placement/canvas implementation. The five owners are common native
  choices, production, diplomacy questions, newspaper and aerial messages.
  Their lifecycle/state queries are controlled; this is not a game session.
  An optional fourth source-directory argument supports frozen-before tests.

## Standalone component fixtures (`tests/native`)

`..\native\run.cmd NEW_OUTPUT [AMIGA_DATA] [ATARI_DATA] [CIV_EXE]` builds the
eight `tests/native/test_native_*.c` programs. Each defines its own stubs for
a subset build, so they stay out of the `build.cmd` test glob. Every program
runs in both native namespaces with its minimal real TU set:

- overlay: canvas composition, capture policy and the input bridge;
- bar and camera: gameplay bar/popup routing and selected-unit framing;
- modal: native modal input (also built by `run-modal-input.cmd`);
- map_probe: ordinary probes make no snapshot allocation or copy. Only the
  product TUs get the memcpy/memmove counters;
- submenu and menu_handoff: nested popups and PLAY/MODAL press ownership;
- menu_audit: every MENU 128 row against the real native fonts and assets.

`prepare-bridge.py` copies the actual `pamiga_input_local()` out of
`pamiga_profile.c`. `prepare-menu128.py` reads the pinned CIV.EXE MENU 128
read-only. The data defaults are the local `_references` copies. The modal
fixture's `TEST_OVERLAY_STAGE` main is not run. It still asserts DIALOG135 as
a generic form and centred MenuZ panels, and the product has since changed both.
