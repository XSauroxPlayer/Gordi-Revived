# Gordi and the Math Invaders Revived

*[Leggi in italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![The maze, first of the six games](docs/screenshot.png)

**Gordi and the Math Invaders** (Compedia; known in Italy as *Gordi contro i numeri*), the adventure that teaches
arithmetic by hunting viruses inside a computer, now runs on Windows 10 and 11 from a folder. This is the English
edition: texts and voices are in English.

The original program stays unchanged: this project gives it its own `WING32.dll`, the old Windows library that the game
draws with, which Windows loads from the game's folder.

## Play

1. Download `Gordi-Revived.zip` from the [Releases](../../releases) page and extract it.
2. Run `Gordi\Math.exe`.

No installation, no CD, no administrator rights. Saves, settings and log stay in the game's folder.

| Action | How |
| --- | --- |
| Everything in the game | the mouse, left button |
| Options in a game (save, sound, main menu) | the round green button at the top right |
| Skip a scene, go back | Esc |
| Window or full screen | Alt+Enter |
| Next picture filter | F6 |

*New game* is the story, *Games* the six games on their own with three levels each, *Learning* the lessons. The film at
the end of the story cannot be skipped: it is so in the original. `Manual.rtf` comes with the game.

## What it fixes

- **No CD, no installation.** The game looked for its disc in a CD drive: here it finds its data in its own folder.
- **WinG.** The game needs a Windows 3.1 library that current Windows does not have. The port has its own, on Direct3D 11.
- **Screen.** The 640x480 picture is enlarged to the whole monitor in its own shape, without changing the resolution or
  the colours of the desktop.
- **Final film.** Played by the port itself, without the old Windows video codecs.

## Settings

`GordiRevived.ini`, beside the game (open it with Notepad):

| Section | Key | Values (default first) | Effect |
| --- | --- | --- | --- |
| `[display]` | `mode` | `borderless`, `window` | full screen or window |
| `[display]` | `filter` | `sharp`, `nearest`, `smooth`, `xbr`, `crt` | how the picture is enlarged |
| `[display]` | `aspect` | `4:3`, `stretch` | original shape or the whole window |
| `[display]` | `integer_scale` | `0`, `1` | only whole multiples of 640x480 |
| `[display]` | `window_scale` | `0`, a number | window size in percent of 640x480 (0 = as large as fits) |
| `[display]` | `vsync` | `0`, `1` | wait for the screen |
| `[display]` | `renderer` | `d3d11`, `gdi` | how the picture is drawn |
| `[debug]` | `log_level` | `1`, `0`, `2` | `GordiRevived.log`: normal, off, detailed |

## Building

You need Python 3 (with `capstone` only for the analysis tools), 7-Zip and Visual Studio 2022 with C++. The game is not in
this repository: `tools\build.py` reads an image of the original CD (the one used here is 370,305,024 bytes, SHA-256
`db70c77634ff4b15e9fd97e3c9b6bf723bd934dd0094c53716c851ddcc495746`).

```
pwsh -File tools/make_dist.ps1 -Iso "path\to\disc.iso"
```

It writes `dist\Gordi\` and `dist\Gordi-Revived.zip`. For development, `python tools\build.py` (with the image in
`iso\gspcd0911a.iso`) makes `game\` and `build.bat` puts the DLL there.

| Path | Content |
| --- | --- |
| `wrapper\src\` | the sources of `WING32.dll` (C): `main.c` start-up and hooks, `wing.c` WinG, `present.c` and `present.hlsl` the picture, `window.c` window and size, `film.c` the final film, `test.c` automatic tests |
| `wrapper\GordiRevived.ini` | the default settings |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (automatic tests), scripts to analyse the program |
| `NOTES.md` | how the game and the port work |

## Testing

`tools/run_test.ps1` runs the game on a hidden desktop, muted, sends it input at given seconds and saves its pictures.
Straight to the main menu and into the list of games, a picture every second:

```
pwsh -File tools/run_test.ps1 -Seconds 8 -Frames 1 -GameArgs "/lng:eng #3" -Events "3:at:478,315"
```

More in `NOTES.md`.

## License

The code in this repository is under the [MIT license](LICENSE). Gordi and the Math Invaders and its data belong to their
rights holders.

## Support

This project is free. If you find it useful, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).
