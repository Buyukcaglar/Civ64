# Sid Meier's Civilization 64bit (civ64)

**[Download](https://github.com/Buyukcaglar/Civ64/releases/latest)** ·
**[User Guide](docs/USER-GUIDE.md)** ·
**[Build it from source](BUILDING.md)**

> **The source code is here.** Since 1 January 2027 this repository holds the source of civ64, with
> **[full build instructions](BUILDING.md)** for Windows 10/11, Windows 7 and macOS. The original game's own code is not
> included: scripts in the build make it from **your own copy** of the game.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/Civ64-01-TitleMenu-Windows.png" alt="The title menu with the Windows graphics"></td>
    <td width="50%"><img src="docs/screenshots/Civ64-02-TitleMenu-DOS.png" alt="The title menu with the DOS graphics"></td>
  </tr>
  <tr>
    <td align="center"><sub>Title menu, Windows graphics</sub></td>
    <td align="center"><sub>Title menu, DOS graphics</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/Civ64-03-GameSetup-Windows.png" alt="The difficulty page of the game setup with the Windows graphics"></td>
    <td width="50%"><img src="docs/screenshots/Civ64-04-GameSetup-DOS.png" alt="The difficulty page of the game setup with the DOS graphics"></td>
  </tr>
  <tr>
    <td align="center"><sub>Game setup, Windows graphics</sub></td>
    <td align="center"><sub>Game setup, DOS graphics</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/Civ64-07-WindowlessPlay-Windows.png" alt="Windowless play with the Windows graphics"></td>
    <td width="50%"><img src="docs/screenshots/Civ64-08-WindowlessPlay-DOS.png" alt="Windowless play with the DOS graphics"></td>
  </tr>
  <tr>
    <td align="center"><sub>Windowless play, Windows graphics</sub></td>
    <td align="center"><sub>Windowless play, DOS graphics</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/Civ64-13-Options-Display.png" alt="The Options dialog, its Display page"></td>
    <td width="50%"><img src="docs/screenshots/Civ64-14-Options-Graphics.png" alt="The Options dialog, its Graphics page with the graphics styles and the Custom graphics mods"></td>
  </tr>
  <tr>
    <td align="center"><sub>Options, Display (new in 1.3)</sub></td>
    <td align="center"><sub>Options, Graphics (new in 1.3)</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/Civ64-11-GamePlay-Windows-Modern-1to1.png" alt="Play with a Modern-style graphics pack at 1:1"></td>
    <td width="50%"><img src="docs/screenshots/Civ64-12-GamePlay-Windows-Modern-1to1-Zoomed.png" alt="Play with a Modern-style graphics pack at 1:1, map zoomed in"></td>
  </tr>
  <tr>
    <td align="center"><sub>A Modern-style graphics pack (obtained separately, not included), 1:1</sub></td>
    <td align="center"><sub>The same, map zoomed in</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/Civ64-09-GamePlay-macOS-Windows.png" alt="Play on macOS with the Windows graphics, windowless"></td>
    <td width="50%"><img src="docs/screenshots/Civ64-10-GamePlay-macOS-DOS.png" alt="Play on macOS with the DOS graphics, windowless"></td>
  </tr>
  <tr>
    <td align="center"><sub>On macOS, Windows graphics</sub></td>
    <td align="center"><sub>On macOS, DOS graphics</sub></td>
  </tr>
</table>

<p align="center">
  <img src="docs/screenshots/OnTheFlyGraphicsSwitch.gif" width="100%" alt="Switching between the Windows and DOS graphics while playing">
  <br>
  <sub><b>On-the-fly graphics switch:</b> press <b>Ctrl+Shift+Backspace</b> (on a Mac <b>Shift+Command+Delete</b>),
  or choose a style on the <b>Options</b> dialog's <b>Graphics</b> page, at any moment, and the same game continues
  with the other graphics.</sub>
</p>

> **AI assistance and disclaimer of liability.** This project was made with the assistance of
> Anthropic's Claude AI. The reverse engineering, the program, the tests and this documentation were
> produced with Claude under my direction, and I tested the results myself. Because the work was
> produced with AI assistance, it may contain errors that neither the AI nor I have found.
> **Therefore the software and the documentation are provided "as is", without warranty of any
> kind, express or implied. You use them entirely at your own risk, and I accept no liability for
> any damage, data loss or other harm arising from their use.** Back up your game files and saved
> games before you use civ64.
>
> **Trademarks and affiliation.** Sid Meier's Civilization, its program, art, sound and data belong
> to their owners. This is a fan project. It is not affiliated with or endorsed by Firaxis Games,
> 2K, Take-Two Interactive or MicroProse. The names of the computers and consoles civ64 can imitate
> (Windows, MS-DOS, Amiga, Atari ST, PC-98, SNES, Roland MT-32) belong to their owners. None of the
> games' files are included here or in the release: you need your own copy of the game to play.

**Sid Meier's Civilization 64bit** (`civ64.exe`, "civ64") runs the original 1992 *Sid Meier's
Civilization for Windows*, the 16-bit Windows 3.1 release, as a native 64-bit Windows program and, since
1.2.2, as a native macOS application (`Civ64.app`, Apple silicon and Intel). It needs no DOSBox, no
winevdm/OTVDM, no Wine and no virtual machine. It plays the whole original game, from the
opening credits to the end games, on your own copy of the game's files. At any moment it can switch the
same running game to the graphics of *Civilization for DOS* and, since 1.3, of the Amiga, Atari ST,
PC-98 and SNES editions, and play the music and sound effects of those editions, each from your own copy
of that edition's files.

## Quick start

The Windows program is below; **on a Mac**, see [Quick start on macOS](#quick-start-on-macos).

**Requirements**

* Windows 10 (version 1607 or later) or Windows 11, 64-bit. No installer, no administrator rights,
  no extra run-time libraries.
* **On Windows 7** (SP1, 64-bit): use `Civ64-Win7.exe` instead, the same program and version built to
  run on Windows 7 as well (not yet run on Windows 7 itself, see the
  [User Guide](docs/USER-GUIDE.md#1-requirements)). Everything below applies to it with
  `Civ64-Win7.exe` in place of `civ64.exe`.
* **Your own copy of Sid Meier's Civilization for Windows** (the Windows 3.1 release), with all of
  its files: `civ.exe`, the `.rsc` and `.wav` files, `civfonts.fon` and the others. civ64 accepts
  exactly one release: `civ.exe` of 832,512 bytes with SHA-256
  `a66ec64020f10adb81613964f3d08a11ea278b6a5a060c8e49d1ea1fd3ba1788`.
* **Optional, for the DOS graphics and sounds:** your own copy of *Civilization for DOS*, version 475.05
  (`CIV.EXE` of 305,030 bytes; the game's own `INTRO.TXT` may still say 475.01). civ64 checks every
  DOS file it uses: all must be the unchanged files of that version. Without it civ64 plays normally
  with the Windows graphics.
* **Optional, for the other editions' graphics and sounds:** your own copies of their files (the Amiga,
  Atari ST, PC-98 and SNES editions; for the DOS game's Roland MT-32 music, the MT-32's ROMs). The
  [User Guide](docs/USER-GUIDE.md#3-where-civ64-finds-the-game) says which files each one needs.

**First run**

1. Download `Civ64-1.3.7-Windows.zip` (on Windows 7: `Civ64-1.3.7-Win7.zip`) from the
   [latest release](https://github.com/Buyukcaglar/Civ64/releases/latest) and unpack it into a folder of its
   own. It holds `civ64.exe` (`Civ64-Win7.exe`), `units.ini`, `README-units.txt` and `recomplauncher.json`;
   `units.ini` and `README-units.txt` are the optional unit rules (below), and `units.ini` as shipped holds
   the original values; `recomplauncher.json` is only read by RecompLauncher
   ([Playing through a launcher](#playing-through-a-launcher)).
2. Run `civ64.exe`. At the first start it asks for one thing only: the game's `civ.exe` (in your
   Civilization for Windows folder) or a ZIP file of the game.
3. civ64 checks what you chose and **copies the files it needs into a `GameData` folder next to
   `civ64.exe`** as `Civ-Windows.zip`, and from then on uses them from there. Your own files are never
   changed, and you are not asked again. Your saved games go to a `Save` folder next to `civ64.exe`.
4. Everything else is up to you, on the window menu's **Options…**: the DOS and other editions' files (a
   card's **Choose files**), your own sounds and graphics mods. civ64 copies each into `GameData` in the
   same way and uses it from the next start.

So the folder of `civ64.exe` must be one you can write to (not `C:\Program Files`), with room for the
copies (a few MB per edition). You can also put the archives into `GameData` yourself
([the file table](docs/USER-GUIDE.md#3-where-civ64-finds-the-game)). Cancel in a file dialog ends the
choice with nothing changed.

**Upgrading from 1.3 or a later version.** Replace `civ64.exe` with the one in the ZIP file; your settings, `GameData` and
`Save` folders stay. Copy `units.ini` beside it only if you want to change unit stats.

**Upgrading from 1.2.5 or earlier.** Replace `civ64.exe`; your settings stay. A game or DOS location you
chose in an earlier version that still exists is copied into `GameData` at the first start of 1.3, without
a question. Version 1.3 no longer looks for `CivWin.zip`, `CivDos.zip` or `MusicSfx.zip` (or the `CivWin`,
`CivDos` and `MusicSfx` folders) next to `civ64.exe`: when civ64 asks for the Windows game, choose your old
`CivWin.zip` (or `civ.exe`), and choose the DOS files and your sounds on the Options dialog; civ64 copies
them into `GameData`. If you played from a `CivWin.zip`, your saves are in `%LOCALAPPDATA%\civ64\CivWin`: copy
the `.SAV` files into the new `Save` folder
([details](docs/USER-GUIDE.md#11-saves-settings-and-the-files-civ64-writes)).

**Options** (new in 1.3). The window menu's **Options…** opens one dialog with three pages:

* **Display:** windowed play with the game's windows drawn as **Simulated Windows 3.1**, **Simulated
  Apple System 7** or as **OS native** windows; **Windowless play**, which shows the menu bar, the map,
  the World Map and the Status panel as one picture like the DOS game's screen; the **OS native menu**;
  **Integer scaling**, **Fit to window** or **Original pixel density (1:1)**, with, at 1:1, the popups and
  the World Map and Status windows drawn 1x, 2x or 3x; the nearest-pixel or sharp filter; **CRT
  scanlines**; 4:3 for the DOS screens; the mouse wheel zoom.
* **Graphics:** the graphics style: **Windows**, **DOS VGA**, **DOS EGA**, **Amiga**, **Atari ST**,
  **PC-98**, **SNES** or **Custom**; the **Custom graphics mods** (community tileset mods for the Windows
  or DOS graphics, and Modern-style graphics packs that you obtain separately) with **Add mod…** and
  **Create mod kit…**; and, on a card that shows **Choose files**, the choice of that edition's files,
  which civ64 copies into `GameData`.
* **Audio:** the music and sound effects of **Windows**, the DOS game's **IBM**, **Tandy**,
  **AdLib/Sound Blaster** or **Roland MT-32** sound, **Amiga**, **Atari ST**, **SNES**, **NEC PC-98**, or
  **Custom** (your own WAV files, none included).

All of these are remembered between runs; the [User Guide](docs/USER-GUIDE.md) has the details.

**Main keys**

| Key or action | What it does |
|---|---|
| Ctrl+Shift+Backspace | Switch to the next graphics style whose files are loaded |
| Alt+Enter | Full screen on or off |
| Ctrl+Shift+Plus, Ctrl+Shift+Minus | Map zoom one step in or out (fifteen sizes from half to double) |
| Ctrl+Shift+0 or Ctrl+Shift+Home | Normal map zoom |
| Mouse wheel over the map | Map zoom around the pointer |
| Click the icon at the left of the title bar, or right-click the title bar | The window menu: Full screen, Options…, Add screen to mod kit, Zoom out, Normal zoom, Zoom in, About, Close; the game pauses while it is open |
| Any key during the opening credits | Skip to the title menu |
| Alt+F4 or the window's close button | Exit (during a game civ64 asks first; save through the game's File menu) |

The full **[User Guide](docs/USER-GUIDE.md)** covers installation, every menu, option and key, the
graphics styles, the map zoom, the window and full screen, saves, settings, the command line and
troubleshooting.

### Playing through a launcher

Two launchers can install and start civ64 for you, RecompLauncher on Windows and macOS. Neither contains or downloads the game: both
need your own folder of Civilization for Windows (the 1992 Windows 3.1 release), the one that holds `civ.exe`
and `civdata0.rsc`.

* **[RecompLauncher](https://recomplauncher.com).** Install civ64 there, pick your game folder once and press
  Play. It starts `civ64.exe --data <your folder>`, so the game is read where it is and nothing is copied.
  Full screen, scaling, the filter, the picture shape and CRT scanlines are settings on the game's page; they
  are passed on the command line, so civ64's own saved settings are left alone unless you pick one. On
  Windows your saves are in the `Save` folder beside the program, which the page's Saves button opens.
  On a Mac it installs `Civ64-1.3.7-macOS.zip` and starts `Civ64.app` the same way; there the game writes its
  saved games (and the `States` folder of the Save States) into the game folder you picked, so pick a copy you
  can write to, not the CD. A scaling, filter or full screen choice made on the page stays in civ64's settings
  on the Mac.
* **[sp00nznet's recomp-launcher](https://github.com/sp00nznet/recomp-launcher).** From the next tagged
  version on, the release also carries `Civ64-Installer-windows-x64.exe`: it asks for your game folder,
  downloads civ64's newest Windows release and gives you a Play button. Until then the same setup runs by
  hand, from a copy of this repository:
  `powershell -ExecutionPolicy Bypass -File launcher\setup.ps1 -Game "<your folder>"`. It puts civ64 into
  `play\` and writes `Civilization (recomp).cmd`, which starts it.

The files of the DOS, Amiga and other editions are still added in the program itself, on **Options…**.

### Quick start on macOS

The macOS application `Civ64.app` is at version **1.3.7**, like the Windows program, with the finer map zoom and the
corrections of 1.3.7:
the Options dialog, every graphics style, the editions' sounds, the window styles, the 1:1 popup sizes, the filters, Save States,
`units.ini`, graphics mods and the mod kit, as on Windows. Only the **OS native** window style is not in it.

**Requirements:** macOS 13 Ventura or later, Apple silicon or Intel; your own copy of Civilization for
Windows (the same release as above) and, optionally, of the other editions.

1. Download `Civ64-1.3.7-macOS.dmg` from the
   [latest release](https://github.com/Buyukcaglar/Civ64/releases/latest), open it and drag `Civ64.app`
   to Applications. civ64 is signed with the developer's Developer ID and notarized by Apple.
2. Start it. At the first start it asks only for the Windows game (its folder, `civ.exe` or a ZIP) and copies
   the files it needs into `~/Library/Application Support/civ64/GameData`. Optionally add `vgasys.fon` from a
   Windows PC (`C:\Windows\Fonts`) to the game's folder for the exact Windows 3.1 font in the game's dialogs.
3. Everything else is on **civ64 > Options…** (Command+,), copied into the same `GameData` folder.
   Upgrading from 1.3 or a later version: drag the new `Civ64.app` over the old one; your settings, `GameData` and saves
   stay. Upgrading from 1.2.5: your settings stay, and the files 1.2.5 used are copied in at the first start.

On a Mac, Option is Alt. civ64's commands are in the **civ64** menu of the macOS menu bar, the game's
own menus are both in its window and in the macOS menu bar, and the keys have Mac shortcuts:
**Command+,** opens Options, **Shift+Command+Delete** switches the graphics, **Command+=**, **Command+-** and **Command+0** zoom the
map, **Control+Command+F** is full screen and **Command+Q** quits. The Windows keys work too. Details:
[User Guide, section 15](docs/USER-GUIDE.md#15-civ64-for-macos).

## What this project is

civ64 is a faithful port, not a remake. The original `civ.exe`, a 16-bit Borland C++ program, was
reverse-engineered from its machine code: all 1,065 of its functions were recovered as readable C
(about 67,000 lines). The 699 functions that can actually run were translated into portable C
(about 124,000 lines), and every one of them was compared instruction by instruction with the
original machine code (137,887 instructions, 11 review rounds). The Borland run-time library was
replaced by an exact re-implementation, and the Windows 3.1 environment the game expects (windows,
dialogs, controls, 256-colour palettes, fonts, timers and 16-bit memory) is re-created inside civ64.
The rules, the computer players, the map generator, the random-number generator, the save files and
the screens are the original's, its bugs included.

Additions only change what you see and hear, never what happens in the game: a resizable window and full
screen, scaling with sharp or smooth pixels, a game screen that grows with the window, 1:1 pixels in
gameplay, a map zoom in fifteen steps, light and dark title bars, windowless play, and the graphics and sounds of
the other editions of the game for the same running game: the DOS version's pictures, palettes, fonts,
menus and screens (with its VGA, EGA or PC-98 driver), the Amiga, Atari ST and SNES editions' own screens,
and graphics mods. Save files keep the original format: civ64 loads saves of the original game, and the
original game loads civ64's saves.

### New in version 1.3.7

Small errors found while the public source code was made: the files that the build makes from the original programs were
compared with civ64's own, and in these places civ64's were wrong. The game itself, its rules and its saves are the same.

* **Amiga sounds:** the tune `winspace` went wrong after 72 seconds.
* **PC-98 graphics:**
  * the city view spaces the citizens of cities of size 11 to 21 as the PC-98 program does;
  * closing the help of a Customize World question brings back the whole screen, not only a part of it;
  * the picture and the answers of the civilization quiz stand 8 PC-98 pixels higher, where the PC-98 program has them;
  * the highlights of the Birth texts stand one or two pixels to the left and lower, a road with no neighbour is drawn
    in its own colour, and a long city name near the map's right edge has one pixel more.
* **DOS graphics:** Escape on the Load and Save screens takes the selection bar away, as in the DOS game.
* **The source code** in [source/](source/) is the code of this version.
* **macOS:** the application is 1.3.7 as well since 2027-01-02, with these corrections and the finer map zoom of 1.3.6.

### New in version 1.3.6

* **Finer map zoom** (on Windows first; on macOS since 1.3.7): fifteen sizes from half to double instead of five, in every graphics style. At the
  sizes between, the screen pixels on a map pixel's edge are mixed from the map pixels they cover, so no row or
  column is left out or doubled. The keys, the mouse wheel and the window menu work as before, one size at a time;
  your remembered zoom keeps its size. `--zoom` now takes `-7` to `+7`
  ([User Guide, section 8](docs/USER-GUIDE.md#8-the-map-zoom)).
* **The source code is published** ([BUILDING.md](BUILDING.md)).

### New in version 1.3.5

* **A crash after a computer player began a spaceship is fixed.** A player reported "General protection fault
  (kind 3) at 77F0:0000 ... invalid selector" after China, second in the space race, began building its spaceship.
  The original game frees the spaceship window when its screen closes but keeps its handle, and uses it again
  when a computer player adds a spaceship part; Windows 3.1 let that pass, civ64 stopped the game. civ64 now
  forgets the handle when the spaceship screen closes. Nothing else in the game changes.

### New in version 1.3.4

* **DOS graphics: p cleans up pollution**, as the DOS game's ORDERS box shows (Settlers on a polluted square);
  Shift+P pillages. Before, p was the Windows game's Pillage key. With the Windows graphics the keys stay the Windows
  game's: K cleans up pollution and P pillages.
* **World Map and Status windows:**
  * a `civ.prf` written by the original game, whose Status window is larger than civ64's, gets civ64's default
    layout;
  * a moved or resized Status window keeps the World Map's width;
  * in DOS graphics without windows, the area beside an open DOS menu shows the map instead of a black block.
* **Display fixes (the 1.3.4 downloads were replaced on 2026-11-26; download again to get them):**
  * with a Modern-style pack, without windows: the drop-down menus show the pack's own dark panels and light
    text instead of grey stone; no strip or rectangle of the classic map beside the sidebar or an open menu; the
    pack's menu bar is drawn;
  * with a Modern-style pack at **Original pixel density (1:1)** without windows, the menu bar and its menus
    are drawn at twice the size, and the map begins below them;
  * a crash when CRT scanlines were switched off with Sharp pixels in a Modern-style pack is fixed;
  * with a Modern-style pack: sentried units are greyed at the smallest map zoom too, and the Intelligence
    Report shows its red and green text and its blue lines again;
  * Amiga and Atari ST graphics: one Esc closes a menu opened with the mouse (it showed the Windows 3.1 screen
    until a second Esc);
  * in a Windows 3.1 style window, the map's scroll thumb keeps its place after 1:1 is switched on and off;
  * a `Civ-Modern.zip` in `GameData` appears in the graphics mods list by itself, and is selected when no mod
    was, so the Custom card can show it.
  * on a Mac, the Modern-style pack's cursor is the size of the Windows game's cursor (it was drawn about twice as
    large).

### New in version 1.3.3

* **macOS: the Options dialog looks like the Windows program's:** the same dark design with its Display, Graphics
  and Audio tabs, rounded panels, the graphics cards with their platform logos, and Done. It is still a macOS
  window with macOS's own controls underneath, and its Display page fits a 13-inch screen.
* **The numeric keypad moves like the arrow keys in menus and dialogs**, as in the DOS game: the game setup
  pages, Diplomacy, the lists, message boxes, the menu bar and the Save/Load slot screens. On the map the keypad
  still moves units, and in text fields it still types digits.
* **Less CPU again, on Windows and macOS.** Only the parts of the picture that change are composed, scaled and
  filtered, and the game checks its screen less often while it waits; on Windows only the changed parts are copied
  to the window. Measured on a Mac, full screen on a 2560x1600 display, DOS graphics without windows at 1:1, idle:
  about 11% of a processor core (1.3.2: about 21%). The Smooth and Scale2x filters at integer scale now take about
  10% (33 to 39% before their part of this work). The Windows program has the same changes; its CPU use was not
  measured.
* **Unit animations keep their pace on slower computers:** the picture's work during the game's timing waits is
  about a quarter of what it was, so a slow computer is much less likely to stretch an attack or a move.
* **A minimised window draws nothing** until it is shown again; the game itself keeps running.

### New in version 1.3.2

* **City names under their cities:** on a large window the map can start above the world's top edge (black
  above the map); the original game then drew every city name as many squares too high as there were rows of
  black. This bug of the original game is fixed in the game's code itself, so the names are right with the
  Windows, DOS and PC-98 graphics alike. Game rules, the random numbers and saved games are not affected.
* **macOS: much less CPU on large displays:** the picture reaches the screen through the graphics processor,
  and only the changed part of it is copied each time.

### New in version 1.3.1

On Windows first; the macOS application has them since its own 1.3.1.

* **Smoothing filters:** the Options dialog's Display page has one **Filter** list: **Sharp pixels** (the
  default), **Smooth** (bilinear), **Smooth, crisp edges** (the earlier Sharp filter) and **Scale2x / Scale3x**
  (stair-steps rounded without new colours). They work on the zoomed map too and together with CRT Scanlines;
  an entry that cannot change the current picture is gray.
* **Save States:** five quick-save slots on the window menu (**Save State**, **Load State**), **Ctrl+F1** to
  **Ctrl+F5** to save and **Ctrl+Shift+F1** to **Ctrl+Shift+F5** to load, through the game's own save and
  load; the files are ordinary saved games in `Save\States`.
* **Unit stats from `units.ini`:** an optional text file beside `civ64.exe` sets the attack, defense, moves
  and cost of any unit for new games, with no hex editing; `README-units.txt` explains it. Both files come
  with the program, so **the downloads are ZIP files from now on**.
* **City names:** every visible city is named in the Windows and DOS graphics (the original names at most 32
  at a time, which left cities without a name on large 1:1 screens); with Modern-style packs names no longer
  flicker over animated water.
* **Graphics mods list themselves:** a tileset mod's archive placed in `GameData` (`Mod-<name>.zip`) appears
  in the Custom graphics mods list without **Add mod…**.
* **Fixes:** DOS EGA draws railroads, city walls and the terrain's shadows black, not magenta; with OS
  native windows the World Map's and Status window's title strips are no longer cut off on Windows 7, and
  leaving a DOS or SNES full screen (the city screen, a report) no longer makes the windows jump and flash;
  the refusal of a SNES cartridge image that is not the USA edition names the edition found.

### New in version 1.3

* **The Options dialog:** the window menu's **Options…** replaces its Display, Map zoom and Graphics
  submenus with one dialog of three pages, **Display**, **Graphics** and **Audio**. It opens on Display,
  and the game pauses while it is open.
* **Five more graphics styles:** **DOS EGA** (the DOS game drawn by its own EGA driver, 16 colours), **PC-98**
  (the DOS game with the pictures, sprites and palettes of the NEC PC-98 edition, in English, with the DOS
  game's Latin font at twice the size), **Amiga** and **Atari ST** (the layouts, art and fonts of those
  editions) and **SNES** (the SNES edition's screens, art, font and windows, with a menu bar at the top
  like the other styles; its intro and Birth run at their own pace, and the Birth follows the setup, as on
  the SNES). Each one is available when its edition's files are loaded, and Ctrl+Shift+Backspace steps
  through them. The DOS VGA, DOS EGA and PC-98 drivers switch live, like the other styles. Every style's
  play fills the window.
* **The editions' music and sound effects:** the Audio page plays the sounds of the Windows game, of the
  DOS game's IBM, Tandy, AdLib/Sound Blaster or Roland MT-32 sound (the MT-32 through a built-in MT-32
  emulation, from your own copy of the MT-32's ROMs), of the Amiga, Atari ST, SNES and PC-98 editions, or
  your own WAV files (**Custom**). The sound source is independent of the graphics style.
* **Window styles:** windowed play can draw the game's windows as **Simulated Windows 3.1**, as
  **Simulated Apple System 7** (System 7 frames, title bars, menus and buttons with a Chicago font), or as
  **OS native** windows: the map, World Map, Status and the game's dialogs become windows of their own with
  Windows' frames. The **OS native menu** shows the game's menus in the window's own Windows menu bar
  (with the Windows graphics).
* **1:1 popups and tool windows:** with **Original pixel density (1:1)**, the game's popups (from the
  Civilopedia to the city view) and the World Map and Status windows can be drawn 1x, 2x or 3x, sharp,
  so that they stay readable on large screens while the map stays at 1:1.
* **Custom graphics mods:** the **Custom** style shows one mod from your list: a community tileset mod for
  the Windows graphics (its `civdata0.rsc` to `civdata4.rsc`) or for the DOS graphics (its pictures and
  palettes), or a **Modern-style graphics pack**. **Add mod…** takes a mod's ZIP or folder and copies it
  into `GameData` as one archive; a mod added twice is recognised by its content. Whatever a mod lacks or
  that civ64 cannot use is drawn from the original game. No mods or packs are included.
* **Modern-style graphics packs and the mod kit:** civ64 can show a separately obtained graphics pack in
  civ64's Modern pack format over the Windows graphics. **Create mod kit…** writes a local web page for
  making such a pack: every picture a pack can replace, with its name, a reference picture made from your
  own game files and pictures of where it is used (the window menu's **Add screen to mod kit** adds the
  current screen), and a check of a pack that lists what is missing or wrong.
* **GameData and Save folders:** whatever files you choose for an edition (the Windows game at the first
  start's only question, everything else on the Options dialog) are checked and copied into a `GameData` folder next to `civ64.exe`, only the
  files civ64 needs, as one archive per edition (`Civ-Windows.zip`, `Civ-DOS.zip`, `Civ-Amiga.zip`,
  `Civ-AtariST.zip`, `Civ-PC98.zip`, `Civ-SNES.zip`, `CustomMusicSfx.zip`; the MT-32 ROMs as
  `MT32-ROMs.zip`, which you put there yourself), and the game uses them from there, read in memory. The
  copy is checked before it replaces an archive, the same files are never copied twice, and your own files
  are never changed. Saved games, the preferences, the Hall of Fame and the replays go to a `Save` folder
  next to `civ64.exe` (if it cannot be written, `%LOCALAPPDATA%\civ64\Save`).
* **Fix, Windows graphics:** a road or railroad on an ocean square (the original's well known bug, kept
  playable) is now drawn over that square's own coast, without the land slivers and wrong shores the
  original drew.
* The program's version information and its About box say 1.3, in `civ64.exe` and `Civ64-Win7.exe`; the
  About box also carries the notices of the MT-32 emulation and of the Chicago font.
* The macOS application is 1.3 as well (`Civ64-1.3-macOS.dmg`), with everything above except the OS native
  window style; its `GameData` folder is in `~/Library/Application Support/civ64`.

### Earlier versions

* **1.2.5:** 1:1 pixels in gameplay, never more than the whole world.
* **1.2.4:** five map zoom levels; `Civ64-Win7.exe` for Windows 7.
* **1.2.3:** every DOS file civ64 uses is checked, and the first wrong one is named.
* **1.2.2:** the macOS application; two DOS-graphics fixes.
* **1.2.1:** reworked CRT scanlines, windowless menus with a stone background, the torch cursor over the
  menus, the pause while the window menu is open.
* **1.2:** windowless play fills the whole window.
* **1.1:** windowless play, 4:3 for the DOS gameplay, CRT scanlines, your own music and sound effects.
* **1.0:** the whole original game, recovered from the original machine code, with the DOS graphics
  profile for the same running game.

Each [release](https://github.com/Buyukcaglar/Civ64/releases) has its full notes.

### Recovery coverage

![Recovery coverage of civ.exe: summary figures, where every code byte went, every function in address order and the recovery stages](docs/recovery-coverage.svg)

Every function of `civ.exe` has been recovered to C, and all 699 live game functions are ported into
civ64: **91.5% of the executable's code bytes**. The other 8.5% is the Borland C run-time library
(3.6%, replaced by civ64's own run-time layer) and dead code that nothing can call (4.9%). Details,
evidence and caveats: [docs/recovery-coverage.md](docs/recovery-coverage.md).

## What this repository holds, and why

| | |
|---|---|
| **Here now** | This README, the [User Guide](docs/USER-GUIDE.md) and the complete project documentation in [docs/](docs/README.md): the design, the fidelity register, the feature list, the DOS-profile tables, the phase and unit records, the reviews, the audits, the measured test results and the screenshots. Since 2026-11-26 also the files two launchers read ([Playing through a launcher](#playing-through-a-launcher)): `recomplauncher.json` for RecompLauncher, which every Windows release ZIP also holds, and `launcher/` and `.github/workflows/installer.yml` for sp00nznet's recomp-launcher. The program itself is attached to each release as `civ64.exe` (since v1.2.4 also `Civ64-Win7.exe`, the build for Windows 7), and since v1.2.2 also the macOS application (`Civ64-1.3.5-macOS.dmg` in v1.3.5, `Civ64-1.3.4-macOS.dmg` in v1.3.4, `Civ64-1.3.3-macOS.dmg` in v1.3.3, `Civ64-1.3.2-macOS.dmg` in v1.3.2, `Civ64-1.3.1-macOS.dmg` in v1.3.1, `Civ64-1.3-macOS.dmg` in v1.3, `Civ64-1.2.5-macOS.dmg` in v1.2.5, `Civ64-1.2.4-macOS.dmg` in v1.2.4, `Civ64-1.2.3-macOS.dmg` in v1.2.3, `Civ64-1.2.2-macOS.dmg` in v1.2.2): the [latest release](https://github.com/Buyukcaglar/Civ64/releases/latest) is [v1.3.7](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3.7) (`Civ64-1.3.7-Windows.zip`, `Civ64-1.3.7-Win7.zip` and the macOS application 1.3.5); the earlier ones are [v1.3.5](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3.5) (`Civ64-1.3.5-Windows.zip`, `Civ64-1.3.5-Win7.zip` and the macOS application 1.3.5), [v1.3.4](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3.4) (`Civ64-1.3.4-Windows.zip`, `Civ64-1.3.4-Win7.zip` and the macOS application 1.3.4), [v1.3.3](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3.3) (`Civ64-1.3.3-Windows.zip`, `Civ64-1.3.3-Win7.zip` and the macOS application 1.3.3), [v1.3.2](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3.2) (`Civ64-1.3.2-Windows.zip`, `Civ64-1.3.2-Win7.zip` and the macOS application 1.3.2), [v1.3.1](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3.1) (from this version the Windows programs are in ZIP files, each with `units.ini` and `README-units.txt`; with the macOS application 1.3.1), [v1.3](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.3) (with the macOS application 1.3), [v1.2.5](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.5) (with the macOS application 1.2.5), [v1.2.4](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.4) (with the macOS application 1.2.4), [v1.2.3](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.3) (with the macOS application 1.2.3), [v1.2.2](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.2) (with the macOS application), [v1.2.1](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2.1), [v1.2](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.2), [v1.1](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.1) and [v1.0](https://github.com/Buyukcaglar/Civ64/releases/tag/v1.0). |
| **The source code** | Since 2027-01-01, in [source/](source/): the Windows 3.1 emulation layer, the Windows and macOS hosts, the presentation (scaling, map zoom, the graphics styles), the sounds, the tests, the build scripts, and the recompiler that makes the game core from your own `civ.exe`. How to build it: [BUILDING.md](BUILDING.md). |
| **Not published** | The recovered C of `civ.exe` and the game core translated from it, the C run-time library translated the same way, 33 presentation files that follow the code of the Windows, DOS, PC-98, Amiga or Atari ST program, the disassembly listings and the tools that read them, the original game's string inventory, every file of the original games, and any graphics mod or graphics pack. |

The recovered C and the core translated from it are readings of the copyrighted original program,
so they are not published. In their place the build has a recompiler
([source/port/recomp](source/port/recomp)), which makes an equivalent core from the machine code of your own copy, and the 33 presentation files from your own
copies of the editions they follow. The interface between the two is published: the names, addresses, parameters and stack frames of the game's functions and
the layout of its data, which this project worked out. The released `civ64.exe` contains none of the original games' files or
bytes (Windows, DOS, Amiga, Atari ST, PC-98 or SNES), no MT-32 ROM, no music and no graphics pack, and
neither does `Civ64.app`: they read your own copies at run time (`civ64.exe` from the archives it copies
into its `GameData` folder) and check the Windows and DOS files against the exact supported releases. The
documentation describes the work in full; where a record quoted program code, the public copy
condenses that passage into a description ([audit summary in docs/README.md](docs/README.md#9-how-the-public-copy-was-prepared)).

## Documentation

* [BUILDING.md](BUILDING.md): how to build civ64 from source.
* [docs/USER-GUIDE.md](docs/USER-GUIDE.md): how to install, run and play civ64.
* [docs/README.md](docs/README.md): the whole work from start to finish (phases, methodology,
  tests, findings and measured data) with an index of every document.

## Licence

civ64's licence ([LICENSE](LICENSE), and its About box) is the MIT licence, Copyright (c) 2026 Onur BUYUKCAGLAR, for
the port's own code. It does not cover Sid Meier's Civilization, its program or its data, which
belong to their owners. Since 1.3 `civ64.exe` (and `Civ64.app`) also contains, unchanged, the MT-32 emulation library
libmt32emu 2.8.3 of the [Munt](https://github.com/munt/munt) project (GNU LGPL 2.1 or later), and an
adaptation of the font "Chicago 12.1" by kamekku14, after "Chicago 12" by Damien Guard (Creative Commons
Attribution-ShareAlike 3.0) for the Simulated Apple System 7 window style; the About box shows their
notices and the LGPL's text.

**Written offer (LGPL).** For at least three years from the release of version 1.3, anyone who has `civ64.exe`, `Civ64-Win7.exe` or `Civ64.app` (in `Civ64-1.3-macOS.dmg`) may ask for the complete source code of the libmt32emu 2.8.3 contained in them, together with the material needed to relink the program with a changed version of that library, as section 6 of the GNU LGPL 2.1 requires. It is given free of charge, apart from any cost of the medium. Ask by opening an issue in this repository: [github.com/Buyukcaglar/Civ64/issues](https://github.com/Buyukcaglar/Civ64/issues). The library's unchanged source is in [source/port/third_party/mt32emu](source/port/third_party/mt32emu) and also available from the [Munt](https://github.com/munt/munt) project.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="40"></picture></a> <a href="https://recompstore.com/dev/buyukcaglar"><img alt="Verified developer on RecompStore" src="https://recompstore.com/assets/press/verified-dark.svg" height="40"></a> <a href="https://playported.com/ports/2622-sid-meiers-civilization/"><img alt="Listed on PlayPorted" src="https://playported.com/badge.svg" height="40"></a>
