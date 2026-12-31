# Gordi and the Math Invaders: notes

## The disc

- CD "gspcd0911a" (GSP, English edition), 370,305,024 bytes, SHA-256
  `db70c77634ff4b15e9fd97e3c9b6bf723bd934dd0094c53716c851ddcc495746`. InstallShield 6 cabinet: `tools/is6cab.py` reads it.
  Only `Math.exe` and `math.ini` come from the cabinet; the data (`MATH1E.*`, `FINALE.AVI`, the other ini files) are in
  the disc's root. `Manual.DOC` is an RTF document.
- The only language is English. Texts in `math.ini` have a section per language (`[ENG]`), chosen by `/lng:eng`.

## The program

`Math.exe`: PE32, Delphi, base 0x400000, SHA-256 in `tools/build.py`, no copy protection.

- **CD check**: the data's drive must be a CD-ROM (`GetDriveTypeA`) *and* have no free space (`GetDiskFreeSpaceA`);
  otherwise "CD Error !" and a debug mode with message boxes and a frame counter. Our DLL answers both questions so.
- **Command line**: `/lng:<language>`; a last parameter `#N` starts from scene N (`#3` = main menu; numbers past the table
  raise a range error of the game's own). The DLL adds `/lng:eng` when `/lng:` is missing.
- **Scene loop** 00435628, scene number in 0043bc58, scene kinds in 0043542c.
- **Keys**: Esc skips / goes back, Enter and space go on. Words typed and closed by `+` are the developers' commands (TM
  shows debug messages, PG<n> jumps).
- **Drawing**: 8-bit WinG bitmaps, always top-down (GetObject does not say so), two pages in turn, copied with WinGBitBlt.
- **Saves**: `Math1.all`, in the game's folder, six places; created empty when the game first looks for it.
- **Final film**: 0042d8b0 reads `FINALAVI` in `math.ini` and calls 0040d340 (Pascal string in eax), which plays it with
  MCI commands and waits for the notifications. Nothing ever sets the flag (0043aa48) that would let a key stop it.
- The mouse is ignored for about two seconds while a menu comes in: test events must wait.

## The port: `WING32.dll`

Loaded by the unchanged exe from its own folder.

| File | Content |
| --- | --- |
| `main.c` | start-up, settings, IAT hooks: command line, drive type and free space, files (log only) |
| `wing.c` | the WinG functions on DIB sections; every blit reads its source bitmap again |
| `present.c`, `present.hlsl` | the picture enlarged on Direct3D 11, or GDI |
| `window.c` | window or borderless, Alt+Enter, F6, mouse in the game's 640x480; `ChangeDisplaySettings` never reaches Windows |
| `film.c` | `mciSendCommandA` for `.avi`: 995 frames of 85 ms, 8-bit, with sound as the clock |
| `test.c` | background tests (events described at the top of the file) |

The names imported by the exe are read by mapping the file (`SEC_IMAGE_NO_EXECUTE`): LoadLibraryEx inside DllMain made
the start fail with 0xC0000142.

## Tests

`tools/run_test.ps1`: hidden desktop, muted, one instance at a time, never a change of resolution. Pictures in
`scratch\frames`, contact sheet in `scratch\sheet.png`. `-Fresh` puts the saves and `math.ini` aside and back.

Places in the 640x480 picture: title menu Play (335,314), Credits (335,350); main menu New game (150,110), Learning
(140,300), Load game (320,190), Games (478,315), Exit (485,110); list of games (160,110), (368,130), (270,230), (470,235),
(135,330), (376,333); levels (162,270), (305,270), (455,270); options button in a game (571,53).
Options: Save game (309,305); save and load places 1-3 at (162,168), (290,168), (418,168). A click on a place counts only
about three seconds after its page has appeared; the save is written at once. The `film` event started from the main menu
leaves a black box around the cursor for a moment: an effect of calling the film out of its place in the story.
