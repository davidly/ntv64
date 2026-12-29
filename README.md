# ntv64

Run Commodore 64 software on macOS, Linux, Windows and Raspberry Pi.
Type a BASIC program in the terminal, click the keys on a virtual C64,
or pick a game from the SDL2 launcher.

![ntv64 running the welcome demo with the TV cabinet and clickable keyboard](docs/monitor.png)

The monitor emulates PAL and NTSC video, VIC-II raster effects, sprite
multiplexing and three-voice SID sound. Mount a disk to load and save
programs, or enable the second 6502 in the emulated 1541 for fastloaders.
The emulator also supports CRT cartridges and REU memory expansion.

## Quick start

1. Supply the [four required ROMs](roms/SHA256) in `roms/`. They are not included.
2. Follow the [build instructions](#build-and-test) for your system.
3. Run `./monitor/monitor welcome.bas` on macOS or Linux, or
   `monitor\monitor.exe welcome.bas` on Windows to reproduce the image above.
   For sound, try `sound.bas`. To start at the BASIC prompt, omit the filename.

To test the project without firmware, install the build dependencies and run
`python3 tests/regress.py --ci` (use `python` on Windows).

## Guides

| Task | Guide |
| --- | --- |
| Load and save programs, use a 1541, boot GEOS or insert a cartridge | [Disks and expansion](docs/storage.md) |
| Find compatible games and their controls | [Games and demos](docs/games.md) |
| Play a note or test audio | [SID sound](docs/sound.md) |
| Choose a video standard or explore CPU, CIA and VIC-II timing | [Hardware and timing](docs/hardware.md) |
| Run regressions, CPU vectors or native C benchmarks | [Testing and benchmarks](docs/testing.md) |
| Connect physical joysticks or boot directly to BASIC | [Raspberry Pi](pi/README.md) |

## Before you build

This source repository contains no Commodore firmware, game binaries,
disk images or prebuilt emulators. Supply your own authorized copies of
the four files listed in [roms/SHA256](roms/SHA256) under `roms/`.
The build checks their hashes offline and embeds them in both local
executables. Keep those executables and `roms.hxx` private unless you
have permission to redistribute the firmware. See [Build and test](#build-and-test).

The ntv64 emulator source is available under the [MIT License](LICENSE).
Third-party games and firmware retain their own terms.
Upstream game notices in `games/` are retained for reference.
Only obtain and use external files you have permission to use.
The optional game tests and download scripts are separate from CI.

## Build and test

Use a C++17 compiler, Python 3, pkg-config and SDL2 for both builds. On macOS use the Xcode command line tools and
`brew install pkg-config sdl2`. On Ubuntu use
`sudo apt install build-essential python3 pkg-config libsdl2-dev`.

```sh
./m.sh
./smoke.sh
python3 tests/timers.py
./monitor/m.sh
./monitor/monitor --smoke
python3 test-sound.py
```

The sound test uses SDL's disk driver on Windows, macOS and Linux to check the
recorded pitch, noise and release from both programs without speakers.
SDL prints a diagnostic when it selects the disk driver.

On Windows, open an x64 Visual Studio 2022 developer prompt with
Python 3 on PATH. From the repository root run the following commands.
The first two install the checksum-verified [SDL2 VC development archive](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10)
under your local application data directory and select it for this session.
Skip them if `SDL2_DIR` already points to the extracted directory.

```bat
powershell -NoProfile -File setup-sdl.ps1
set "SDL2_DIR=%LOCALAPPDATA%\ntv64\SDL2-2.32.10"
m.bat
smoke.bat
monitor\monitor.exe sound.bas
```

Use the Ubuntu instructions in WSLg. Test keyboard focus, sound,
fullscreen entry and exit with F11, and F12 keyboard input interactively.
Headless tests cannot check the physical display or speakers.

For headless Linux run `xvfb-run -a ./monitor/monitor --smoke` with Xvfb and
xauth installed. The monitor test injects text and an edit into the input
handler and checks screen RAM and the rendered border. It does not test
physical keyboard focus.

## Run

From the project root, start either frontend.

```sh
./ntv64
./monitor/monitor
```

At READY. try these lines, pressing Return after each one.

```basic
10 FOR I=1 TO 10
20 PRINT I;I*I
30 NEXT I
LIST
RUN
```

In the monitor, try `POKE 53280,2` for a red border and `POKE 53281,0`
for a black background. Reset to restore the original colors.

Run a numbered ASCII BASIC listing by passing its path to either executable.
The host types the listing into the ROM editor and enters RUN. Use fewer
than 80 characters per line. Lowercase ASCII is folded to uppercase, including
inside strings. The console also accepts a stream of direct commands.

```sh
./ntv64 hello.bas
./monitor/monitor hello.bas
printf 'PRINT 6*7\n' | ./ntv64
```

The console uses your terminal's line editing. Press Ctrl+C during a running
program for RUN/STOP and Ctrl+D on an empty line to exit. GET receives
terminal input after Return. Console output is plain text and skips graphics
and most PETSCII controls. Use the monitor for full-screen editing.

| Monitor key | Function |
| --- | --- |
| Arrows, Backspace, Insert | Move, delete, insert |
| Home / Shift+Home | Home / clear screen |
| Esc or Ctrl+C | RUN/STOP |
| Ctrl+R or Command+R | Cold reset, discarding the program |
| Ctrl+Shift+R or Command+Shift+R | Switch PAL/NTSC and cold reset, discarding the program |
| Ctrl+V or Command+V | Type clipboard text into the C64 |
| Page Down (Fn+Down on Mac) | Hold for maximum speed with sound muted |
| F9 | Toggle keyboard joystick controls |
| F10 | Toggle TV cabinet |
| Command+Return on Mac or F11 | Toggle fullscreen |
| F12 or Command+K | Toggle direct C64 keyboard scanning |

## Monitor controls

The monitor opens inside a woodgrain color TV cabinet. Click BRIGHT or
CONTRAST to increase the setting, Shift-click or right-click to decrease it,
or scroll over the dial. POWER quits immediately and discards unsaved edits.
F10 hides both the TV and keyboard for a screen-only view.

### Click the C64 keyboard

Click a key top to type, or point at a symbol on the front of a key and
click it directly. For example, click the spade on A or the heart on S.
The left graphic corresponds to Commodore (C=) and the right to Shift.
The number keys have clickable color and reverse-video labels. Click the
lower face of a function key for F2, F4, F6 or F8.

Click Shift, C= or Ctrl before another key to apply that modifier once.
Shift Lock stays on until clicked again. In games and F12 matrix mode,
hold the mouse button to hold a switch. You can still use the physical
keyboard. Losing focus releases all keys.

## Game launcher

![Launcher browsing the included BASIC examples](docs/launcher.png)

To browse the examples shown here, run `./launcher/launcher .` from the repository root after building.

Use the SDL launcher to browse local games in the original C64 character
set. Supply the ROMs above first. On macOS or Linux run the following from
the repository root. The build also refreshes the monitor.

```sh
bash launcher/m.sh
./launcher/launcher
```

On Windows use the developer prompt and SDL2 setup under
[Build and test](#build-and-test), then run `m.bat` and
`launcher\launcher.exe`. For Raspberry Pi GPIO joysticks use
`bash pi/build.sh` and `./pi/launcher`. See the [Pi guide](pi/README.md)
for wiring and optional boot straight to the library.

| Action | Keyboard | Joystick |
| --- | --- | --- |
| Move | Up / Down | Up / Down |
| Page | Left / Right or Page Up / Page Down | Left / Right |
| First / last | Home / End | |
| Jump to next matching title | Letter or digit | |
| Play | Enter or Space | Fire |
| Return from a game | F8 or close the monitor | Pi reset button |
| Rescan / quit library | F5 / Esc | |

Either Pi port works. The menu also accepts SDL joysticks with a hat or
the first two axes and button zero. In-game controls remain the monitor's
keyboard and Pi GPIO mappings. Release Fire before selecting again. Save
your progress before leaving a game. Returning closes the emulated machine.

The default library scans `games/` and `games/extras/` relative to the
installation. The launcher does not download games. Add your own PRG,
D64, G64, CRT or BAS files, or use [the game test setup](docs/games.md#additional-game-tests).
Pass a directory to scan it and its extras subdirectory instead.
Use `./launcher/launcher --list` to inspect resolved entries and settings.
The default view hides known test fixtures. Save overlays are always hidden.

The launcher recognizes the documented filenames, selects a disk entry,
chooses host loading or full 1541 emulation and sets the initial keyboard
mode. For example, Laser Invaders loads its named PRG, Terminal Walker
uses the drive CPU and The Queen's Footsteps starts in text mode.
The supplied games.d64 compilation has seven separate choices. Unknown
D64s default to the first PRG and the 1541. G64s use serial LOAD and RUN.
For unusual disks with a different boot command, use the monitor directly.
Video detection and explicit VIC overrides work as in the monitor.
Some games change controls during play. Use F9 for joystick mode and F12
for direct keyboard scanning as needed.

## Raspberry Pi Zero 2 W

The optional [Pi build and wiring guide](pi/README.md) covers two physical
joysticks, reset and shutdown buttons, monitor and 1541 LEDs, a standalone
diagnostic and booting directly to BASIC. Standard builds do not claim GPIO.

## Known limitations

- The console displays plain text. Use the monitor for graphics, direct keyboard
  scanning and games that depend on raster timing.
- PAL and 65-cycle NTSC are supported. The older 64-cycle NTSC VIC-II is not.
- SID filter response and combined waveforms are approximations. Writes to
  `$D418` support [4-bit sample playback](docs/sound.md) and can cause audible
  clicks when the volume changes abruptly.
- Some custom loaders need 1541 mode. Persistent custom disk layouts and weak
  bits are unsupported. Keep backups of disks with important saves.
- Cartridge flash programming and persistent cartridge saves are unsupported.
  Tape loading is unavailable.

When reporting a problem, include the host OS, program name, video standard,
drive mode and steps to reproduce it. Please leave ROMs and game images out
of issue attachments.
