# ntv64

A Commodore 64 BASIC V2 emulator for macOS, Linux and Windows. The console and SDL2
monitor run the same MOS 6502 core and the C64 BASIC and KERNAL ROMs. The
monitor supports 40 by 25 text, 320 by 200 high-resolution bitmaps and
160 by 200 multicolor bitmaps. Both frontends run independently.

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

## Raspberry Pi Zero 2 W

The optional [Pi build and wiring guide](pi/README.md) covers two physical
joysticks, reset and shutdown buttons, monitor and 1541 LEDs, a standalone
diagnostic and booting directly to BASIC. Standard builds do not claim GPIO.

## Before you build

This source repository contains no Commodore firmware, game binaries,
disk images or prebuilt emulators. Supply your own authorized copies of
the four files listed in [roms/SHA256](roms/SHA256) under `roms/`.
The build checks their hashes offline and embeds them in both local
executables. Keep those executables and `roms.hxx` private unless you
have permission to redistribute the firmware. See [Build and test](#build-and-test).

The emulator source uses [CC0](LICENSE), following the ntvao core.
The third-party games and firmware discussed below are outside that
dedication. Upstream game notices in `games/` are retained for reference.
Only obtain and use external files you have permission to use.
The optional game tests and download scripts are separate from CI.

## Game launcher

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
D64, G64, CRT or BAS files, or use [the game test setup](#additional-game-tests).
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

## Benchmark the monitor

Run `./monitor/monitor --benchmark` on Linux or macOS, or
`monitor\monitor.exe --benchmark` on Windows. Use a release build.
No game, display or audio device is needed.

A built-in 6510 program updates character RAM and moves a sprite with
all eight sprites enabled. The emulator runs the CIA timer, synthesizes
three SID voices and draws each VIC-II frame into memory. After 20 warm-up
frames it times 500 frames at maximum speed and prints the emulated clock
rate in MHz, frames per wall-clock second and percentage of real time.
For example, 200% means the workload ran twice as fast as the C64.
Allow extra headroom for SDL presentation, cabinet drawing and audio
playback, which are excluded from the timing.

The default is PAL with the drive and analog filter off. To measure
individual costs, try these variations on Linux or macOS.

```sh
NTV64_VIC=6567R8 ./monitor/monitor --benchmark
NTV64_1541=1 ./monitor/monitor --benchmark
NTV64_PAL=1 ./monitor/monitor --benchmark
```

The first selects NTSC timing. The second runs a 1541 CPU loop polling a
VIA timer without disk I/O. The third adds the analog PAL display filter.
The settings can be combined. Compare runs with matching settings, clock
counts and image checksums. The checksum covers the rendered pixels only.

## Mount a D64 disk

Both frontends mount one D64 as device 8. Give a second
argument to start a program by its disk name, or omit it to start at
the BASIC prompt. The disk stays mounted across a reset.

```sh
./monitor/monitor games/games.d64 scroll
./monitor/monitor games/games.d64 '*'
./ntv64 games/games.d64
```

At the BASIC prompt, use these commands one at a time. Loading the
directory replaces the BASIC program in memory.

```basic
LOAD "$",8
LIST
LOAD "SCROLL",8,1
RUN
```

The locally built sample disk includes SCROLL, SNAKE, 2048, SHOOTER, SHOOTER15,
ROCKET and BITMAP. For ROCKET, use `SYS 49152` instead of `RUN`
after a manual `LOAD "ROCKET",8,1`. Direct launch handles this for you.
Use the monitor for games. The CLI can also list the directory in a pipe.

```sh
printf 'LOAD "$",8\nLIST\n' | ./ntv64 games/games.d64
```

Names accept a drive prefix such as `0:`, `?` for one character and
`*` for the rest. For example, `LOAD "$:SH*",8` selects a partial
directory. `LOAD "NAME",8` relocates to the BASIC program area and
`LOAD "NAME",8,1` uses the PRG header address. VERIFY compares the
file with current RAM. BASIC can change loaded bytes when it relinks
line pointers or uses string space, so VERIFY can report differences
even on an unchanged disk.

Standard 35-track images and 40/42-track extensions are accepted with
or without appended error bytes. The host loader ignores error bytes. Free space
uses the standard 35-track allocation map. The loader follows closed
PRG files through the standard KERNAL LOAD vector.

### Running a 1541 fast loader

Set `NTV64_1541=1` to use the 1541 with a D64 on device 8. Both
frontends can run a second 6502 with the 1541 DOS ROM. It exchanges IEC
signals with CIA2 and reads GCR-encoded sectors through two 6522 VIAs.
A named program still starts through the host shortcut. Its later
disk requests go through the emulated drive, including code uploaded by
a fast loader. To exercise the initial serial transfer too, omit the
entry name and type `LOAD"*",8,1` and `RUN` at the BASIC prompt.

```sh
python3 games/get-extras.py
NTV64_1541=1 ./monitor/monitor games/extras/raid.d64 '*'
NTV64_1541=1 ./ntv64 games/games.d64
```

Raid on Fort Knox Deluxe uses Krill's loader in this mode. Press F at
the title and steer with WASD. The same game uses a KERNAL fallback
in the default mode.

For [Mineshaft Gap](https://drmortalwombat.itch.io/mineshaft-gap), place
the author's D64 at `games/extras/mineshaftgap.d64`. This optional
download stays outside Git. Run the following command.

```sh
NTV64_1541=1 ./monitor/monitor games/extras/mineshaftgap.d64 '*'
```

Press F at the title to reach the bunker menu. Use W/S to select
**Save to Disk** and F to confirm. Wait until saving finishes before
closing the emulator. Start the same command again to restore your
bunker from `games/extras/mineshaftgap.saves.d64`. The game checks
for its DIGGER file when you leave the title screen.

Six more optional D64s from Dr. Mortal Wombat run with the same command.
Place each original disk in `games/extras/` using the filename below.
`python tests/extras.py` checks each available game on a temporary disk copy.

| Game | Filename | Tested through |
| --- | --- | --- |
| [Terminal Walker](https://drmortalwombat.itch.io/terminal-walker) | `termwalker.d64` | Fastload and enter the first level |
| [Soiled Iron](https://drmortalwombat.itch.io/soiled-iron) | `soilediron.d64` | Fastload and walk across the ramparts |
| [Broken Altars](https://drmortalwombat.itch.io/broken-altars) | `brokenaltars.d64` | Select Start Campaign and reach the isometric map |
| [Roguebot](https://drmortalwombat.itch.io/roguebot) | `roguebot.d64` | Enter the first room |
| [Comchinko](https://drmortalwombat.itch.io/comchinko) | `comchinko.d64` | Launch a ball and score 12 |
| [Trenchangle](https://drmortalwombat.itch.io/trenchangle) | `trenchangle.d64` | Write GEOTSTATE and reach The Race |

To try Terminal Walker, run
`NTV64_1541=1 ./monitor/monitor games/extras/termwalker.d64 '*'`.
Press F at the title, wait for the story screen, then press F again.
Use W/A/S/D to move.

### Reading G64 disks

Open a version 0 G64 with `./ntv64 disk.g64` or `./monitor/monitor disk.g64`.
Both automatically enable the 1541. Type `LOAD"$",8` and `LIST` for the
directory or `LOAD"*",8,1` and `RUN` to start the first program. The D64
entry-name shortcut is unavailable for G64. After typing RUN, press F9
to enable joystick controls for games such as Raid and Termwalker. With the drive motor stopped,
drop a G64 or D64 onto a monitor already running the 1541 to exchange disks.

G64 images are read-only. The drive follows the recorded bits through
the end of each track and back to its start, detects sync, and assembles bytes
at arbitrary bit offsets. It accepts half-tracks and speed maps. A track
with a single speed code takes 200,000 drive clocks per revolution (300 rpm).
Explicit speed maps set the bit timing for each group of four bytes.
The G64 reader models divider pulses and noise in long runs of zero bits.
Repeated reads of a weak field can differ. Reset starts the same sequence
again for reproducible testing. This is a bit-level approximation. It does
not capture analog flux timing or guarantee compatibility with protected disks.
The tests include a shifted directory and program, a custom track at 35.5
and serial startup of seven games on temporary G64 images. The optional
VICE suite checks 35-, 40- and 42-track scanning, speed and alignment.

### Optional 1541 fastloader tests

With the C64 and drive ROMs installed, run either test from the repository root.

```sh
python3 tests/fastload.py krill /path/to/lest-c64/krill
python3 tests/fastload.py bitfire /path/to/bitfire
```

The runner builds temporary D64 and bit-rotated G64 disks. Each PAL and NTSC
run installs the loader once, disables the KERNAL and requests A, B, C, then A
again. Before each request it fills RAM with the complement of the expected
bytes. It checks that drive code runs in RAM and compares every transferred
byte. Add `--programs a.prg b.prg c.prg` to substitute three local programs
for the generated data. Each must load entirely within $0800–$CFFF. The
runner tests transfers only and does not launch those programs.

The binaries are external. The runner checks their hashes because it calls
specific machine-code entry points.

* **Loader by Krill** (Gunnar Ruthenberg), version 194. Use
  [LEST's krill directory](https://github.com/needlestack/lest-c64/tree/fb2e20a34239f032dcb05dc9b15f55a693cbf0f1/krill)
  with the installer at $09C0 and the resident at $0400.
* **Bitfire** (Tobias Bindhammer). Use a disposable copy of
  [this revision](https://github.com/bboxy/bitfire/tree/e22bbdea0d22d57c6a27589f532a6b4c56d5aea6).
  Set `CONFIG_LOADER_ONLY` to 1 in `config.inc`. For this test build,
  replace the contents of `music.inc` in the disposable copy with the
  two definitions below. The test never calls the playback hook.
  Build with GNU Make, ACME and a C compiler using `make -C loader`
  and `make -C d64write`. The test calls $1000 and $F022.

```asm
link_frame_count=768
link_music_play_side1=770
```

### Drive timing and limitations

The drive uses instruction-level synchronization and byte-level D64 rotation. A compatibility adjustment lets the stock drive ROM tolerate
C64 interrupts during the IEC attention handshake and end-of-information
timing. Uploaded drive code keeps its normal timing.

Uploaded loaders can step out to tracks 40 or 42 on extended D64s.
These images are write protected. The stock DOS still uses its standard
35-track allocation map. In 1541 mode D64 error bytes 2, 3, 4, 5, 9 and 11 affect the
encoded sync marks, headers or data. DOS reports errors 20, 21, 22, 23,
27 and 29 respectively. Other error bytes are ignored. On writable
35-track images the drive can write temporary raw data to tracks 36–42.
These tracks are discarded when changing disks or closing the emulator.

Head settling is approximate. Rapid phase changes can miss steps. The
monitor models disk removal and insertion with three 160 ms intervals
on the write-protect sensor. The monitor still requires a stopped motor
before exchanging disks.
The drive tests upload the same reader through the DOS command channel
for D64 and G64. It waits for SYNC to end and then waits for the first
byte-ready pulse. Tests cover all four density zones and the last track
of each D64 geometry. A separate test compares SYNC, byte-ready and
the data latch on every drive clock while a G64 sync mark straddles
the track index at eight different bit alignments.

The drive accepts standard sector writes on 35-track images. When the write gate closes,
ntv64 decodes the GCR data, checks its checksum and publishes that sector
to the save copy. A disk exchange, head step or motor stop invalidates
an open sector write. A stale or failed host write switches the drive to
write protection. A multi-sector save can be incomplete if interrupted.

### Formatting a 35-track D64

Use the 1541 ROM mode (`NTV64_1541=1`) with a writable standard D64.
**A successful format replaces any existing progress in the save copy.**
Back up that copy first. To name the disk WORK with ID 01, enter
this program in a fresh BASIC session

```basic
10 OPEN 15,8,15,"N0:WORK,01"
20 INPUT#15,E,E$,T,S:PRINT E;E$;T;S
30 CLOSE 15
RUN
```

The ROM calibrates the drive and writes and verifies all 35 tracks.
Wait for `0 OK`. The new disk has 664 free blocks. ntv64 stages the
format in memory until it has decoded all tracks, the allocation map
and an empty directory. If interrupted, reopen the disk to discard
the unfinished format. The original D64 stays unchanged when mounted
by its original name. Opening a `.saves.d64` directly updates it in place.

Persistent custom layouts and weak bits are unsupported. See the [1541 service manual](https://www.devili.iki.fi/Computers/Commodore/C1541/Service_Manual/Page_09.html)
and [VICE drive memory mapping](https://github.com/VICE-Team/svn-mirror/blob/main/vice/src/drive/iec/memiec.c).

### Saving progress in both modes

On the first successful write to a standard 35-track disk, ntv64
creates a complete writable copy beside it. For example, mounting
`games/queensfootsteps.d64` and saving creates
`games/queensfootsteps.saves.d64`. Launch the original path again to
resume using that copy. The original image stays unchanged. Opening
a `.saves.d64` directly updates that copy in place.

With the emulator closed, back up the copy to keep a checkpoint.
Move it aside to return to the original disk, including after replacing
the original with a different version. The directory must be writable.
A second emulator session with an older disk view cannot overwrite
newer progress. Reopen the disk to see the newest version.

The following details apply to the default host disk interface.
Use `SAVE "NAME",8` in BASIC to create a PRG or `SAVE "@0:NAME",8`
to replace it. PRG and SEQ streams support reading and writing through
KERNAL file channels. A channel reads the entire file, including a
PRG's load address. Each logical file has its own position. Output is
committed on CLOSE. Extended images are read-only. CIA2 port A reads
the idle IEC clock and data lines high and reflects the C64's own
inverted output drivers. Open channel 15 to read drive status. For example,
`OPEN 15,8,15,"S0:OLD SAVE"` removes one unlocked file from the save
image. Read the result with `INPUT#15,E,E$,T,S` and use `CLOSE 15`.
The scratch command accepts S or S0 and rejects wildcards. Other DOS
commands, PRINT#15, full IEC signaling, REL files, fast loaders and
custom drive code remain unsupported in the default mode.

To build the optional sample disk, supply the PRGs described below in
`games/` as `scroll.prg`, `snake64.prg`, `t2048.prg`, `space-shooter.prg`,
`space-shooter-15.prg` and `rocketlnd.prg`. Build the intro with
`./games/bitmap/build.sh` (ACME and Python 3), then run
`./games/build-disk.sh` with cc1541 installed.
Run `python tests/disk.py` after building the CLI to check the disk reader,
secondary loads and a complete monitor launch through BASIC.

## Play The Queen’s Footsteps, Part 1

This illustrated adventure by Davide Bucci was ported to StoryTllr64
by Marco Giorgini. The [GPLv3 game and source](https://github.com/MGProduction/The-Queen-s-Footsteps/tree/03bcd10baa787b6e46145829b5493ac0b7342638)
are available upstream. The download script checks the SHA-256 digest
of the unmodified D64. The disk is kept outside Git.

```sh
python games/get-queen.py
./monitor/monitor games/queensfootsteps.d64 '*'
```

At the title press **F9** once to switch from joystick controls to
text entry. Tap **Space** at each ellipsis to advance the introduction.
At the hotel room prompt try **TAKE BROCHURE**, **SOUTH**, **SOUTH**,
**NORTH**, **NORTH**, then **INVENTORY**. Press Return after each command.
Type **SAVE** at the game prompt to save or replace your progress.
To restore, launch the same disk, switch to text input, advance to
the prompt, type **LOAD** and press **Y** when asked to confirm.

Run `python tests/queen.py` to exercise that sequence. It fetches the disk if
missing. The engine loads ADVCARTRIDGE through KERNAL LOAD and opens
individual room pictures as PRG streams. The test checks room titles,
the retained inventory item and the logical file count after returning.
It saves twice on a temporary disk and launches a second process to
verify the latest room and inventory. Your own saves are untouched.

## Try the keyboard matrix

Run `./monitor/monitor keyboard.bas` and press **F12** or **Command+K**
on a Mac. Hold keys to see the corresponding switches on the 8 by 8
grid. Press **Escape** to end the demo and toggle direct input off again
to type at the BASIC prompt. The window title indicates direct input.

Use direct input for programs that scan CIA1. It temporarily takes over
the joystick keys and suspends normal text entry. F12 returns to the
previous mode. F9 changes joystick mode and exits direct input. The
monitor clears held keys on a mode change, reset or loss of focus.

Letters, digits, Return, Space, both Shift keys, comma, period, minus,
semicolon and slash use their named keys. Other bindings follow this table.

| Host key | C64 switch |
| --- | --- |
| Backspace or Delete / Insert | DEL / Shift+DEL |
| Right / Down | Cursor right / down |
| Left / Up | Shift+cursor right / down |
| F1, F3, F5, F7 | Native function keys |
| F2, F4, F6, F8 | Shift plus the preceding odd function key |
| Escape / Home | RUN/STOP / HOME |
| Alt or Option / Caps Lock | Commodore / Shift Lock |
| Tab or Ctrl | CTRL (use Tab to avoid monitor shortcuts) |
| Backtick / Page Up | Left arrow symbol / up arrow symbol |
| Left bracket / right bracket | @ / * |
| Backslash / apostrophe | £ / colon |
| Equals / End | + / = |

CIA1 ports A and B support scanning in both directions through the data
direction registers. Multiple closed switches can produce phantom keys
as on a physical matrix. Shift Lock shares left Shift. Clicking RESTORE
triggers a separate non-maskable interrupt. The terminal version
continues to use line input.

Run `python tests/keyboard.py` to exercise every matrix position through the
emulated CPU and SDL event handler, then check the BASIC demo.
| Ctrl+Q or Command+Q | Quit |

## Play Snake

Run `./monitor/monitor games/snake64.prg` in a graphical session. The snake
starts moving right after a short introduction. Press **Return** to pause
or resume, **Z** to turn left, and **/** to turn right relative to the
snake. Eat the colored targets to grow. After a collision wait two seconds
and press Space for a new round. Esc interrupts BASIC. Use the monitor
for games because terminal output does not show direct screen RAM writes.

The test program is David R. Van Wagner's
[Snake for Commodore](https://github.com/davervw/c-snake/tree/1610eb5a053f4147376370e5461276e732005335),
an unchanged C64 PRG distributed under the [MIT license](games/Snake-LICENSE.txt).
Run `python tests/snake.py` for an automated round offscreen. The test sends events to the monitor input handler
and checks the screen and color RAM for movement, pause, growth, collision
and restart.

Both frontends can load tokenized BASIC PRGs at $0801, including
files that start with a zero at $0800 before the first BASIC line.
They check the chain of BASIC line pointers, load the program after ROM
initialization, set the BASIC variable pointers and enter RUN. Standalone PRGs that fit entirely in $C000–$CFFF are loaded at their
header address and started with SYS at that address. The monitor enables
keyboard joystick controls automatically for these programs and for BASIC PRGs that start
with SYS and include a binary payload. F9 toggles
them for other games or returns the keyboard to text entry.

Some games start during `LOAD` by overwriting the KERNAL return
address. The launcher accepts a program starting in page one if it
covers $01F8–$01F9 and the saved address plus one points inside the
loaded bytes. It feeds the selected PRG through the ROM's device 8
load path. This works for standalone PRGs and named D64 entries.
Other autostart mechanisms may still need a custom loader.

## Additional game tests

Run `python tests/extras.py` to fetch and test all thirty games. The script
downloads the original game files at pinned Git revisions,
verifies their SHA-256 digests and caches them in `games/extras/`.
The suite runs Black Jack, Briscola, The Uni Games, Motron and Raid
with both the host loader and the 1541 ROM. It also checks Mineshaft Gap
when its optional D64 is present. The latter test saves a bunker to a
temporary disk copy and checks its map in a new process. To fetch the thirty games separately, use `python3 games/get-extras.py`.

The suite runs the full PAL set first, then repeats Ping Pong, Hammurabi,
Ghost Hour, Hangman XL, Tiny Bubbles and Panik Boom on the NTSC 6567R8.
It also repeats Space Firehawk, Stercore XD, Death Weapon and Dead Test
when their files are present. Input timing differs between models. For
example, Stercore XD alternates the player sprite while the shield is
active. The NTSC test checks the blink before steering to the same X
position as the PAL test.

Use PAL for the pinned Raid on Fort Knox Deluxe disk. With a 1541 ROM
its loader stalled on NTSC in both ntv64 and VICE 3.9 x64sc.

The suite also checks these optional standalone games from
[Dr. Mortal Wombat](https://drmortalwombat.itch.io/). Put the original PRGs
in `games/extras/`. They run without the 1541 option. For example, run
`./monitor/monitor games/extras/minotrace.prg` and use F and W/A/S/D.
The tests send joystick input and check the VIC screen address, enabled
sprites and rendered colors at the indicated scene.

| Game | PRG | Scene |
| --- | --- | --- |
| [Ball and Chain](https://drmortalwombat.itch.io/ball-and-chain) | `ballnchain.prg` | Score table |
| [Beltrunner](https://drmortalwombat.itch.io/beltrunner) | `beltrunner.prg` | Ship shop |
| [Corescape](https://drmortalwombat.itch.io/corescape) | `corescape.prg` | Scrolling playfield |
| [Gates of the Ancient](https://drmortalwombat.itch.io/gates-of-the-ancient) | `goftancient.prg` | Cockpit |
| [Metal Mayhem](https://drmortalwombat.itch.io/metal-mayhem) | `metalmayhem.prg` | Split-screen arena |
| [Minotrace](https://drmortalwombat.itch.io/minotrace) | `minotrace.prg` | Maze turn |
| [Overload](https://drmortalwombat.itch.io/overload) | `overload.prg` | Reactor controls |
| [Plekthora](https://drmortalwombat.itch.io/plekthora) | `plekthora.prg` | First wave |
| [Portal Buster](https://drmortalwombat.itch.io/portal-buster) | `portalbuster.prg` | Ship and portals |
| [Shallow Domains](https://drmortalwombat.itch.io/shallow-domains) | `shalldom.prg` | Hex map |

Seven more optional PRGs use the same directory. Extract the PRG from
each ZIP and rename files as shown. For keyboard prompts in Broken Crown
and Light Cycle Duel Deluxe, press F12, then Space. Press F12 again to
return to joystick controls. Kosmodrom starts with about nine seconds
of black screen.

| Game | PRG | Tested behavior |
| --- | --- | --- |
| [Broken Crown](https://barracudabits.itch.io/broken-crown) | `bcjoywadx.prg` | Move east on the overworld |
| [Light Cycle Duel Deluxe 1.3](https://fuzzybad.itch.io/c64-light-cycle-duel-deluxe) | `lightcycle.prg` | Start a match and draw two colored trails |
| [Kosmodrom Christmas Preview](https://b4sh3cl1ps3.itch.io/kosmodromzv) | `kosmodrom.prg` | Score six points and lose a life |
| [Brick's Revenge](https://amazinglyawfulgames.itch.io/bricks-revenge) | `bricks.prg` | Move the paddle during play |
| [The Konia Project](https://back2the8bit.itch.io/the-konia-project) | `konia.prg` | Start a phone minigame |
| [Pogo Bot 1.2](https://lukkal-software.itch.io/pogobot) | `pogobot1.2.prg` | Bounce in Meadow with paired sprites |
| [Space Firehawk](https://senkel64.itch.io/space-firehawk) | `sfirehawk64.prg` | Increase the score from 10 to 20 |

Launch a game with `./monitor/monitor games/extras/mm.prg`, replacing
`mm.prg` with another PRG below. The tests send SDL key events or
type BASIC input and inspect each running game without changing its code.

| Game | File | Controls and checks |
| --- | --- | --- |
| [MultiMan](https://github.com/reineckm/c64MultiMan) | mm.prg | Arrow keys move and jump. Checks the $0800 load, two aligned sprites and landing. |
| [Ping Pong](https://github.com/domsim1/Ping-Pong-C64) | pong.prg | F serves, W/S move the paddle. Checks rendering and a bounce beyond X=255. |
| [C64Wolf](https://github.com/nicolabrogelli/C64Wolf) | wolf.prg | WASD moves the wolf. Checks movement in four directions. |
| [Ray's Pills](https://github.com/juliannemosca/rays-pills) | rays-pills.prg | Space starts and shoots. Checks a hit, score and remaining pills. |
| [Hangman XL](https://github.com/jaydarkseed757/c64-hangman) | hangman-xl-packed.prg | Press F12 or Command+K to type letters in direct keyboard mode. Checks decompression under BASIC ROM, losing a round and restarting. |
| [DEFUSE 64](https://github.com/JoshLeonard/defuse64) | defuse64.prg | F starts and confirms the briefing. Return selects a module and Backspace exits. Checks the countdown and screen at $C000. |
| [Ghost Hour](https://github.com/borje/ghosthour) | ghosthour.prg | Press F on the title and story screens. A/D walk and W jumps. Checks movement and the candle sprite. |
| [Dreadcastle](https://github.com/codeEbooks/Dreadcastle_C64) | dreadcastle-1.2.prg | F starts. W+F turns Oscar into a bat, W flaps and S+F changes him back. Checks both transformations and flight. |
| [Cryptmorrow](https://github.com/codeEbooks/Cryptmorrow_C64) | cryptmorrow-1.0.1.prg | Press and release F to start. WASD moves and F attacks. Checks the strike direction and weapon retraction. |
| [Parking Ticket](https://github.com/ruerob/parking_ticket_c64) | parking.prg | Tap F to advance through the instructions. Checks the switch to the parking grid and the first point. |
| [Laser Invaders](https://github.com/TedDallas/laserinvaders) | laserinvaders.d64 | F starts, WASD steers. Checks a disk launch, scoring and a lost life. Use the disk entry below. |
| [Hammurabi](https://github.com/ByronStout/Hammurabi64) | hammurabi.prg | Press a key to begin. Type numbers and press Return. Checks land, food and seed decisions through the year two report. |
| [Tiny Bubbles](https://github.com/SPixs/TinyBubbles) | TinyBubbles.d64 | A/D aim and F shoots. Checks stack autostart, raster interrupts, SID noise and scoring. |
| [Hearts ’n Bones](https://github.com/vandabbin/hearts-n-bones) | hearts.d64 | Command+K or F12 enables direct keys. Space continues and F1 starts play. Checks serial startup and tile reveal. |
| [C64maze](https://github.com/DarwinNE/C64maze) | c64maze.prg | P opens the map. T/F/G/V navigate. Checks the bitmap map and corridor view. |
| [C64 Circuits](https://github.com/sidchoudhuri/c64circuits) | c64circuits.prg | R reveals, X blocks a cell and Return checks the solution. |
| [Tenlander](https://github.com/rosdec/lander64) | tenlander.prg | Toggle F9 for joystick input. W fires the engine. Checks fuel use and the return to BASIC after a crash. |
| [Balloon Flight](https://github.com/stefanpn/balloonflight) | balloonflight.prg | Tap F to launch and gain altitude. Checks lift and game over. |
| [Black Jack](https://github.com/carloBarazzetta/CARD_Games_C64) | blackjack.d64 | G starts play. Checks the multi-stage loader, player registration and bet confirmation. |
| [Briscola](https://github.com/carloBarazzetta/CARD_Games_C64) | briscola.d64 | P starts play. Checks the English loader through the first deal. |
| [The Uni Games](https://github.com/ricardoquesada/c64-the-uni-games) | unigames.d64 | Space continues from the splash screen. F selects. Checks both runners and all eight sprites. |
| [Motron](https://github.com/mokrates/c64-tron) | motron.d64 | Enter two names, then F9 for joysticks and Space to start. Checks trails and scoring. |
| [Ronino](https://github.com/simopa/RONINO) | ronino.prg | Use arrows and Space. Checks the first move and the computer's reply. |
| [Gladsheim](https://github.com/troydtaylor/gladsheim) | gladsheim.d64 | F12 for direct keys, N for a new party, Return for defaults. V saves and L loads. Tests two saves and a restore on a temporary copy. |
| [Raid on Fort Knox Deluxe](https://github.com/arekbr/Raid-on-fort-Knox-deluxe--C64-PAL-Release) | raid.d64 | F starts play. WASD steers. Checks BOOT's KERNAL fallback, maze and both border displays. |
| [Panik Boom](https://github.com/FabrizioRadica/C64PanikBoom_RogueLike) | panik_boom.prg | F starts and shoots. WASD moves. Checks ammunition and a hit. |
| [Snek64](https://github.com/jmarucha/snek64) | snek64.prg | F starts. WASD steers. Checks the switch from the sprite menu to the playfield and a wall collision. |
| [Crow Boy demo](https://github.com/de-mux/c64-crowboy-demo) | crowboy.prg | F starts, A/D run and W jumps. Checks background scrolling, jumping and landing. |
| [Back to Nature](https://github.com/gborp/back-to-nature-c64-remake) | nature.prg | Press a key and answer the prompts. Checks the transition from the demo to the selected skill level. |
| [C-Rex Offline](https://github.com/wertstahl/C-Rex-Offline-C64) | rex.prg | Wait for the intro, then press F to start and W to jump. Checks a jump, collision and score. |

Start a disk game with its entry name or quote the wildcard to select the first PRG.

```sh
./monitor/monitor games/extras/laserinvaders.d64 LASERINVADERS
./monitor/monitor games/extras/TinyBubbles.d64 '*'
./monitor/monitor games/extras/hearts.d64 '*'
./monitor/monitor games/extras/gladsheim.d64 '*'
./monitor/monitor games/extras/raid.d64 '*'
```

## Play Zwei hoch 11

Run `./monitor/monitor games/t2048.prg`. Press F1 to start. On a Mac
you may need to hold Fn or Globe while pressing a function key. Leave
keyboard mode selected. Use W/A/S/D to shift up/left/down/right, U to
undo, and K then Y to quit to BASIC. F5 on the title screen toggles
sound. The game checks for a high-score file on device 8. The emulator
reports the drive as absent, so scores do not persist between sessions.

[Martin Grap's game](https://github.com/rmsk2/c64_2048/tree/69a45d444857333f6325651ceed976b6a4790f28)
is [MIT licensed](games/T2048-LICENSE.txt). The PRG was assembled
from that revision with `acme -l t2048.txt t2048.a` and renamed from
`t2048` to `t2048.prg`. Two BASIC lines set the device number and
execute SYS 2076. The game itself runs as 6502 machine code.

Run `python tests/t2048.py` to exercise the title effect, sound option, timer,
moves, undo, game over, restart and exit.
The test uses the symbol addresses from the pinned build and sends
keyboard events through the monitor handler.

## Try the bitmap intro

Run `./monitor/monitor games/bitmap.prg`. Tap **Space** on the multicolor
sunset to see the high-resolution wireframe landscape. Tap it again to
load the scrolling shooter title and once more to start playing.

The [intro](games/bitmap/intro.asm) displays the sunset in VIC bank 1
using screen RAM, color RAM and the shared background color. It then
switches to bank 2 and displays the landscape from RAM under BASIC ROM.
It returns to bank 0 and jumps to the original shooter at $0810. The
game code comes from [Jared Evans](games/Scroll-LICENSE.txt) and is
identical to the payload of `games/scroll.prg`.

To build the PRG from a local scroll.prg, install ACME and run
`./games/bitmap/build.sh` with Python 3 available. Run `python tests/bitmap.py`
to verify both rendered pictures and the transition to gameplay.

## Play the scrolling shooter

Run `./monitor/monitor games/scroll.prg`. Press **Space** to start.
Use **I** for up, **J** for left, **K** for down and **L** for right.
Tap **Space** to shoot or hold it and release for a charged beam.
The default joystick mode maps Space to joystick 1 fire and passes
I/J/K/L through the matrix. Direct keyboard mode also works.

The tested PRG was built from Jared Evans's
[scroll.asm](https://github.com/jaredevans/c64-shmup/blob/bc6130711cffd17d169c917a5a09feac213ced6a/scroll.asm)
with `acme -f cbm -o scroll.prg scroll.asm` under the
[MIT license](games/Scroll-LICENSE.txt). This revision has sound effects
and predates the bitmap splash screen and background music.

Run `python tests/scroll.py` to test character decoding and sprite collisions,
then check that the score label stays fixed as the playfield moves through
all eight horizontal offsets and switches screen buffers. The test also
steers the ship in all four directions and fires.

## Play Space Shooter with Bunkers

Run `./monitor/monitor games/space-shooter.prg`. Press **F** to start
and hold it to fire. Use **A** and **D** to steer left and right.

The tested [Space Shooter with Bunkers](https://github.com/lvcabral/spaceshooter/tree/426a2d978dfa7a1d83ea27be83b6c07680ef5990)
is the unchanged [MIT-licensed PRG](games/Space-Shooter-LICENSE.txt)
from before the game added sprite multiplexing. It uses five multicolor
sprites and three single-color sprites together. Its trailing padding
loads into physical RAM under BASIC ROM.

Run `python tests/shooter.py` to check color decoding, expansion, transparency
and collisions, then start the game, check the ship colors on screen,
steer in both directions and score a hit.

## Play the 15-sprite version

Run `./monitor/monitor games/space-shooter-15.prg`. The controls are
the same. This [later Space Shooter build](https://github.com/lvcabral/spaceshooter/tree/acd5da364ba985faee4046b1b83cb182860ede9a)
uses Cadaver's sprite multiplexer to display 14 aliens and a player ship
with eight hardware sprites. The [same MIT license](games/Space-Shooter-LICENSE.txt)
applies. The second run in `python tests/shooter.py` checks for four rows of
aliens and the ship in one frame, then waits for a scoring hit.

## Play Rocket Lander

Run `./monitor/monitor games/rocketlnd.prg`. This two-player game uses
both joystick ports. On one keyboard, hold **W and Up Arrow together**
to start. The two ships overlap for a few seconds before takeoff.

| Action | Pilot 1 (green, port 2) | Pilot 2 (blue, port 1) |
| --- | --- | --- |
| Start another round | W | Up Arrow |
| Start with scores reset | S | Down Arrow |
| Thrust | F | Space |
| Steer while thrusting | A / D | Left / Right Arrow |

To try a landing solo, start both ships, wait for movement, then hold F
and Space together for about one second. Let go and drift into the right
wall to stop horizontal movement over the one-point pad. Once both ships
land, the instructions reappear. Use Ctrl+R or Command+R for a cold reset.

[William J Koontz's Rocket Lander](https://github.com/wjkoontz/rocket-lander-c64/tree/3946939e1899b0888a7c0efa940f626a434dfbed)
is the unchanged upstream PRG ([MIT license](games/Rocket-Lander-LICENSE.txt)).
It starts at $C000 without a BASIC launcher. Run `python tests/rocket.py` for
an automated round. It sends key events to the monitor and checks both
ships, steering, thrust, the SID gate, fuel consumption, landing, scores
and restart.

## SID sound

Run `./monitor/monitor sound.bas` or `./ntv64 sound.bas`. The example cycles
through triangle, sawtooth, pulse and noise using all three voices.
At READY. type RUN to repeat it. Try a sustained tone in direct mode:

```basic
S=54272:POKE S+24,8:POKE S,69:POKE S+1,29
POKE S+5,35:POKE S+6,166:POKE S+4,17
```

Enter `POKE S+4,16` to release the note or `POKE 54296,0` to silence all
voices. As on hardware, returning to READY. does not close a voice's gate.

Both frontends use SDL2 for 48 kHz mono playback. The first nonzero SID
write opens the default audio device. A missing device produces a warning
and BASIC continues silently. Set `NTV64_MUTE=1` to skip opening the device.
In Ubuntu under WSLg, leave the WSLg PulseAudio connection enabled. A Lima
VM with only X11 forwarding needs separate audio routing for audible sound.

The [SID register map](https://www.c64-wiki.com/wiki/SID) starts at $D400.
The model uses a PAL clock of 985248 Hz, three oscillators, pulse width,
noise, gate and ADSR, oscillator sync, ring modulation, a multimode resonant
filter and master volume. Writes and reads of POTX, POTY, OSC3 or ENV3
set the internal bus value returned by write-only and unused registers.
Bus decay is not modeled. OSC3 and ENV3 advance to the CPU read cycle. The
6581 model includes saw MSB feedback, noise tap writeback and temporary
OSC3 retention after waveform deselection. The analog filter, combined
waveform levels and discharge times are approximate. Analog chip
variation and volume-register sample playback are outside this model.

The pulse comparator takes one clock to reach the output. A rising
edge on accumulator bit 19 advances the noise register two clocks later.
Combined triangle, saw and pulse selections $30, $50, $60 and $70
use a shared 16 KiB lookup table generated on first use. The model
uses clusters of high phase bits for triangle plus saw and weighted
neighboring bits for pulse pairs. It was calibrated against the eight
bits readable through OSC3. The lower four DAC bits are set to zero
for these combinations.

[SID tests](tests/sid.cxx) compare 15 register traces, all 4,096 phase
positions for each combination, 10 frequency and pulse-width sweeps
and 990 envelope retriggers with checksums from standalone reSID
(libsidplayfp 2.16.0, 6581 mode). The sweeps check OSC3 on every clock
and include sync and ring modulation. No external SID library is
needed to run the tests. Filter tests check the response near the pulse
fundamental and sweep all 16 resonance settings. They do not measure
the analog response of a physical chip.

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

## Regression suite

Run the same Python 3 commands from the repository root on Windows,
macOS and Linux. Substitute `python3` where needed. Windows uses the x64
developer prompt and `SDL2_DIR` described above. The scripts use the Python
standard library and the project's native build tools.

| Command | Checks |
| --- | --- |
| `python tests/regress.py --ci` | Firmware-free builds and synthetic device tests used by GitHub Actions |
| `python tests/regress.py` | Rebuild both frontends and run the local ROM suite |
| `python tests/regress.py --games` | Local ROM suite plus the sample disk, games and available cartridges |
| `python tests/regress.py --opcodes` | Local ROM suite plus 2,440,000 CPU vectors and 12 JAM opcodes |
| `python tests/regress.py --all` | Firmware-free checks, local ROM suite, games and CPU vectors |
| `python tests/t2048.py` | Only the T2048 game test |

Use `python tests/regress.py --all --jobs 8` to cap parallel work at eight
jobs, or `-j 1` for serial troubleshooting. The default uses the CPU count
and about one worker per GiB of physical RAM, capped at 16. Use a smaller
limit on memory-constrained hosts. Independent builds, devices and games
can overlap, so output order varies. Each disk scenario keeps its own
temporary media. The monitor smoke test and recorded sound tests run alone.
The CPU suite prepares vectors concurrently and checks them in opcode order.
The individual ci.py, drive.py, extras.py and opcodes.py scripts also accept
`--jobs`. The worker limit does not constrain internal compiler threads.

For incremental test builds, install ccache and add `--ccache` to the
regression command. This is opt-in. Keep the local compiler cache private
because objects may embed firmware. Remote ccache storage is disabled for
these compilations. Test objects use a reproducible build timestamp.
Both release frontends still use the normal build scripts.
The separate `--cache PATH` option selects the CPU vector directory.

Use `--ci` without other suites. It builds in an isolated source copy with blank firmware
and a tiny 6510 echo routine. It checks GETIN, keyboard and joystick input,
CPU timing, cartridges and devices. No firmware or binaries are published.

The local suite requires the ROMs listed in `roms/SHA256`. It checks BASIC,
monitor input, PAL raster demos, CIA timers, banking, keyboard input, SID
synthesis and recorded audio. The drive test exchanges BASIC programs on
temporary disks between host and 1541 ROM modes. Automated runs use SDL
dummy and disk drivers. Check desktop focus and speakers separately.

For `--games` and `--all`, prepare the sample disk and PRGs described above.
The runner downloads the thirty pinned games and The Queen’s Footsteps
if missing. It uses temporary copies for save tests. VICE, GEOS and native
compiler benchmarks take separate external inputs. Run their individual
commands below when you have those files.

The first vector run downloads about 1.1 GiB to
`~/.cache/ntv64/6502-2f6980a`. Pass `--cache PATH` to select another
directory and enable the vector tests. You can combine `--games` with
`--opcodes` or `--cache PATH`.

### Endurance tests

The short clock and audio checks run in `--ci`. For longer sessions use
the local ROMs and run any of these commands from the repository root.

```sh
python3 tests/endurance.py
python3 tests/endurance.py --games --saves 1024 --geos /tmp/GEOS64.ZIP
python3 tests/endurance.py --sanitize --cycles 10000000 --games --frames 2000 --saves 4
```

The default run alternates two temporary disks for 4,096 save and reload
checks. It exercises the audio queue and compares the 6510, VIC-II, CIA,
SID and drive clocks over five billion C64 cycles. Both CPUs execute
three-cycle loops. The drive can finish up to two clocks behind because
it waits for enough time to execute a whole instruction. The silent
playback clock carries fractional microseconds across CPU slices.

* `--saves N` also runs N BASIC saves through the 1541 ROM. Each save
  is loaded in fresh processes using both disk backends.
* `--games` uses temporary copies of `TinyBubbles.d64`, `panik_boom.prg`
  and `sfirehawk64.prg` from `games/extras`. After each game's normal
  checks it sends movement and fire input for a million additional PAL
  frames, about 5.5 emulated hours per game. Set `--frames` to a multiple
  of 200 for shorter runs. The runner checks frame progress, CPU jams
  and prolonged static screens. It cannot tell whether a level was won.
* `--geos PATH` runs the separate GEOS suite five times using your archive.
* `--sanitize` enables AddressSanitizer and UndefinedBehaviorSanitizer for
  the native endurance builds on Unix. The separate GEOS build is unchanged.

## Cartridges

Both frontends accept a C64 CRT container as the program argument. Use
the monitor for graphics and joystick input. Press F to start either
game below and use WASD to move. Reset keeps the cartridge inserted
and restores the startup bank. Restart without the CRT to remove it.

```sh
./monitor/monitor games/extras/stercore_xd.crt
./monitor/monitor games/extras/death_weapon.crt
./monitor/monitor games/extras/dead_test.crt
```

These optional images stay outside Git. Place the CRT files from
[Stercore XD](https://github.com/C64CD/Stercore-XD-C64/tree/c550394),
[Death Weapon](https://github.com/C64CD/Death-Weapon-C64/tree/4a2936e)
and [Dead Test](https://github.com/c1570/c64-dead-test/tree/2ace2c0)
in `games/extras` to include them in `python tests/extras.py`. It checks
player movement in both games and reads the zero page, color RAM,
4K RAM and CIA1 Timer A results from the diagnostic screen.

| CRT hardware | Supported behavior |
| --- | --- |
| Normal (0) | 8K and 16K ROMs, GAME/EXROM banking and Ultimax reset and VIC-II fetches |
| Action Replay (1) | Four 8K banks, $DE00 control, 8K RAM and $DF00 RAM/ROM window |
| Final Cartridge III (3) | Four or sixteen 16K banks, $DFFF control, ROM windows and NMI |
| Ocean (5) | Bank selection at $DE00, mirrored 8K banks and the 512K layout |
| Magic Desk (19) | Up to 128 contiguous 8K banks in power-of-two counts, $DE00 bank and disable |
| Super Snapshot V5 (20) | Four or eight 16K banks, $DE00 control, 8K RAM and Ultimax reset |
| EasyFlash (32) | Ultimax startup, $DE00 bank, $DE02 mode, $DF00–$DFFF SRAM |

With Action Replay, Final Cartridge III or Super Snapshot V5 loaded,
press **Command+F** on macOS or **Ctrl+F** in the monitor to press the
cartridge freeze button. The cartridge supplies the NMI handler and any
menu or resume commands. Final Cartridge III preserves the selected bank
on freeze. Action Replay and Super Snapshot select bank zero with RAM at
$8000. Reset restores the startup mapping.

The new mappings were tested with generated CRT programs. Commercial
freezer menus, desktops and fastloaders remain unverified. Freeze is
sampled at an instruction boundary. Action Replay mode $22 approximates
bus contention by exposing cartridge RAM. The optional Super Snapshot
32K RAM expansion is not modeled.

The loader accepts 64-byte CRT headers and 8K or 16K ROM packets.
Unmapped Ultimax reads sample the VIC-II bus. Flash erase, programming and
persistent cartridge saves are unsupported. The generated tests in
`tests/cartridge.cxx` exercise these mappings and malformed images
without distributing any cartridge software. See the
[6510 banking table](https://www.c64-wiki.com/wiki/Bank_Switching)
and [EasyFlash programmer's reference](https://skoe.de/easyflash/files/devdocs/EasyFlash-ProgRef.pdf).

### EasyFlash and hardware diagnostics

For a bank-switched application, place the author's
[ternary.c64 release](https://github.com/demartinogiuseppe/ternary.c64/releases)
in `games/extras/gen.crt`. Start it with `./monitor/monitor games/extras/gen.crt`.
Press Return at the prompt for the default passage. Hold Page Down
(Fn+Down on Mac) to speed up inference. For a custom prompt, enable
direct keyboard input with F12 so the joystick bindings release WASD
and F. The tested image uses 22 banks and has SHA-256
`395227d37cc0c2eae1e6916bd8fdf130ab6b402c854a9a5a8ec85f88e3616f1e`.

The optional runner uses selected PAL exit-code tests from
[VICE-testprogs](https://github.com/libsidplayfp/VICE-testprogs/tree/e7aa2aab2e5ac4208fcd53acd4bb237902149e4f).
Keep this checkout outside ntv64. With the local ROMs and SDL2 installed,
run the following from the ntv64 root.

```sh
git clone --filter=blob:none --sparse https://github.com/libsidplayfp/VICE-testprogs.git ../VICE-testprogs
git -C ../VICE-testprogs checkout e7aa2aab2e5ac4208fcd53acd4bb237902149e4f
git -C ../VICE-testprogs sparse-checkout set CIA VICII CPU interrupts REU C64/carts/ef-test C64/bankio C64/openio general/banking00 general/Lorenz-2.15/src SID/busvalue SID/env_test SID/exp_counter_reset SID/envelope SID/osc3-wave0 SID/oscinit SID/osc_topbit SID/resid-test SID/noiselfsrinit SID/ringmod drive
python3 tests/vice.py ../VICE-testprogs
python3 tests/vice.py ../VICE-testprogs --drive-only
python3 tests/vice.py ../VICE-testprogs --survey --model games/extras/gen.crt
```

Only the test build intercepts writes to `$D7FF`. The default run requires
all 594 regression cases to pass. The optional `--survey` flag includes
any cases marked open in the manifest. Currently both runs cover the same
594 cases. A timeout, missing file, crash or regression fails either run. The optional `--model` test submits an empty prompt, waits for
completion and verifies the screen text against a stored digest.

| Diagnostics | Passed | Open |
| --- | ---: | ---: |
| C64 banking, open I/O and EasyFlash | 3 | 0 |
| CIA | 130 | 0 |
| CPU | 25 | 0 |
| REU | 25 | 0 |
| SID | 29 | 0 |
| VIC-II | 28 | 0 |
| General banking and Lorenz tests | 67 | 0 |
| Interrupts | 12 | 0 |
| 1541 PC64 CPU programs | 220 | 0 |
| 1541 G64 scans, speed and track alignment | 10 | 0 |
| 1541 D64 scans, defaults, disk ID, speed, skew, VIA and mechanics | 36 | 0 |
| 1541 open bus, interrupts, self-test, IEC timing, format, write protection and sustained reads | 9 | 0 |
| **Total** | **594** | **0** |

[tests/vice.txt](tests/vice.txt) lists the selected cases and their cycle
budgets. The runner uses original CIA timing and defaults to the PAL 6569.
Optional columns select the VIC revision and/or the newer 6526A CIA.
Three CIA cases explicitly select NTSC for timer cascading and TOD stability.
The CIA cases include both interrupt delays, serial transfers and direction
changes on both chips, and PAL time-of-day divider and alarm tests. The
4485-specific serial variant and interactive port tests are excluded.
The `--drive-only` subset includes 55 disk cases and 220 CPU programs.
Use `--drive-cpu-only` to run just the standalone PC64 programs directly
on the drive processor in RAM. These check the result bytes and return
to the harness. BRK and indirect JMP lack standalone PRGs in this set.
The local VIA tests also cover timer reload, interrupt acknowledgement
and PHI2 shift output on both chips. External and timer-driven shift
modes remain untested.

A disk path ending in `#NAME` loads that program through device 8. The
drive subset runs 19 VIA programs individually and six speed tests per
disk format. The plotters run continuously, so the runner checks for
at least 12 centered bitmap samples after calibration. RPM3 writes to
track 36. The harness supplies volatile storage for that missing track
on the read-only G64 fixture. No changes are written to the fixture.
The disk-change diagnostic keeps the motor on, so the test exchanges
media directly at the drive and checks the five sensor states printed
by POLLWP. The inertia diagnostic checks rapid and normal stepping.
Standalone drive PRGs boot with a temporary copy of defaults.d64 mounted
before the C64 starts the program. The watchdog must keep exchanging
data, and the IEC delay test must report four in-range measurements.
The format diagnostic formats a temporary image and saves itself on it.
The writer diagnostic uploads code that bypasses DOS and holds the write
gate open over track 18. The test checks that the protected track stays
unchanged. The core drive suite also runs an uploaded GCR reader across
all four density zones on D64 and G64 images and verifies sector writes
by remounting temporary save copies.
The Bitnax test runs for 200 million C64 clocks and checks the repeated
load count and the error counters for all 29 files.

The 6569R1 test checks the extra sprite row at X=$163. The 8565 tests
check light pen timing and the idle fetch just before delayed DMA starts.
That fetch uses $38FF on the 6569 and $3807 on the modeled 8565.
The runner enables the
512 KB expansion only for paths under `REU/`.
The selection excludes probes requiring other hardware configurations,
manual inspection or unsupported loaders.

To measure which emulator code these probes execute, install Clang with
matching `llvm-profdata` and `llvm-cov` tools on macOS or Linux. On macOS
the runner uses `xcrun` to locate the LLVM tools.

```sh
CXX=clang++ python3 tests/vice.py ../VICE-testprogs --survey --coverage ../vice-coverage
```

Open `../vice-coverage/index.html` for annotated sources or read
`summary.txt` for totals. Use a dedicated output directory outside the
repository. The report covers the selected emulator source files in
the VICE harness, including open probes when requested. It excludes
the optional model run, the other regression suites and the GUI.
Coverage measures execution. The guest result determines correctness.

The separate VICE EAPI test requires an injected flash programming
library and is outside this set.

## RAM expansion

Set `NTV64_REU=512` to emulate a Commodore 1750 with 512 KiB of
volatile RAM. The expansion is off by default and disabled when a CRT
is present. It supports stash, fetch, swap and verify, fixed addresses,
autoload, $FF00 triggering and interrupts. DMA pauses CPU execution
while the VIC, CIAs and drive continue. Partial register writes restore
paired bytes from the programmed values. After a verify mismatch on the
penultimate byte, the REU checks the last byte for end-of-transfer status
without advancing the addresses again. VIC bus contention is approximate.

```sh
NTV64_REU=512 NTV64_1541=1 ./monitor/monitor games/geos/GEOS64.D64 GEOS
```

On the GEOS system disk, open CONFIGURE. Select **No Drive** for C to
free its allocation, then **RAM 1571** for B. Choose **file → quit**.
Click drive B to open a 331 KB RAM disk. A RAM disk loses its contents
when the emulator exits. Copy files back to a writable D64 first.

## GEOS 64

Use your personal copy of the [CBM Files GEOS 64 1541 archive](https://www.cbmfiles.com/geos/geos-13.php).
Keep the archive and generated disks private. With the monitor built and the
1541 ROM installed, run the following from the repository root.

```sh
python3 tests/geos.py ~/Downloads/GEOS64.ZIP --output games/geos
NTV64_1541=1 ./monitor/monitor games/geos/GEOS64.D64 GEOS
```

The optional test boots four times, launches geoPaint and geoWrite, types
a document, closes it and verifies the rendered text after a fresh boot.
It also copies Preference Manager onto a RAM 1571 and launches it there.
It uses temporary copies. The Applications disk has little free space,
so each working copy removes the other application through the desktop.
The optional output directory must be new. It receives the system disk
and both working disks before the test document is created. Omit
`--output` to rerun the test without keeping any disks.

The monitor automatically runs the recognized GEOS 64 loader at maximum
speed until the first drive motor stop. This takes a few seconds on a
recent Mac. Pressing a key, clicking, swapping disks or starting a write
cancels automatic acceleration. Set `NTV64_AUTOWARP=0` for normal timing.
Games keep their normal speed during disk access. Hold Page Down for
manual acceleration in any program. The SID continues to run silently
during acceleration and playback resumes at normal speed.

Use the arrow keys to move the
joystick pointer and Space to click. Drop `write.d64` or `paint.d64` onto
the monitor window, then click the drive A icon at upper right once to
refresh the directory. Press Space twice quickly over the application
icon to open it. Toggle F12 for typing and back again for pointer control.

Disk changes require an idle emulated 1541 and a 35-, 40- or 42-track D64.
They preserve the running drive program. Writes use the disk's adjacent
`.saves.d64` copy. When I/O is visible, the unpopulated expansion ports
at $DE00–$DFFF sample VIC-II phase-one fetches and ignore writes.

## Native C compiler benchmarks

[cc64](https://github.com/pzembrod/cc64) is a Small C compiler written
in Forth that runs on the C64. This optional test uses a local checkout
and the same ROMs and build dependencies as the emulator. From the
ntv64 directory after building, run

```sh
git clone https://github.com/pzembrod/cc64 ../cc64
git -C ../cc64 checkout 986217189a0cfd36ff7c45377fb85f2b98646968
python3 tests/cc64.py ../cc64 --basic --output games/cc64
./ntv64 games/cc64/ttt.d64 ttt
```

Omit `--basic` to skip the slower BASIC comparison. Omit `--output`
for a temporary run, or choose a new directory to keep the four D64s.
The images include third-party compiler and runtime files. Keep them
local and out of Git.

For each program the test converts the C source in `tests/cc64/` to
PETSCII and adds it as a sequential file to a clean disk with CC64 and
the C64 runtime. The supplied multi-platform disk returned error 74
when opening a compiler work file in both ntv64 and x64sc 3.9 with
the same drive ROM. The test leaves that disk untouched.

The harness starts the compiler by name and feeds the VolksForth
keyboard buffer. Compilation and linking use the emulated 1541.
A fresh emulator process loads the resulting PRG by name and checks
its printed output. Hello World runs first. The remaining programs
check 1,899 odd primes, 192 digits of e, and three draws (555) with
6,493 tic-tac-toe search nodes. The C search uses a function pointer
to check only the winning lines through the last move.

| Program | Approx. compile and link cycles | C run cycles | BASIC run cycles | C speedup |
|---|---:|---:|---:|---:|
| Hello World | 45,205,655 | 25,815 | | |
| Sieve | 180,774,613 | 5,371,521 | 105,568,509 | 19.65× |
| e | 78,233,789 | 34,044,215 | 484,936,199 | 14.24× |
| Tic-tac-toe | 232,685,089 | 15,282,851 | 2,121,951,509 | 138.85× |

These are emulated PAL clocks with cc64 1.0rc2 on macOS and Linux.
Compilation timing starts with command entry and polls for completion
every 64,000 clocks. Run timing covers RUN through READY, including
screen output, excluding loading and listing entry. The C ports use
16-bit integers and print less status text than the BASIC listings.
The speedups compare these particular programs.

### DurexForth comparison

The [DurexForth](https://github.com/jkotlinski/durexforth) test uses
ACME to assemble the initial kernel. The emulated C64 then compiles
the Forth system from source, saves it through the 1541 ROM, and uses
that system to build each program in `tests/durexforth/`. A fresh
process runs each saved program and checks its output.

```sh
git clone https://github.com/jkotlinski/durexforth ../durexforth
git -C ../durexforth checkout b41c99a307216f51023c8e10af181a879551582e
python3 tests/durexforth.py ../durexforth --output games/durexforth
./ntv64 games/durexforth/ttt.d64 ttt
```

Set `ACME` to the assembler path or pass `--kernel PATH` for a matching
preassembled kernel from the upstream `durexforth.prg` build target.
Omit `--output` to use only temporary files. The optional output
directory must be new. Keep these third-party system disks local.

The four disk names are `hello`, `sieve`, `e` and `ttt`. Each contains
the benchmark, its Forth source as `SRC`, and the interactive system.
Try defining a word from the command line with

```sh
printf ': twice dup + ;\n21 twice .\n' | ./ntv64 games/durexforth/hello.d64 durexforth
```

| Program | Forth compile and save cycles | Forth run cycles | Speedup over BASIC | C speedup over Forth |
|---|---:|---:|---:|---:|
| Hello World | 52,525,571 | 155,025 | | |
| Sieve | 77,161,566 | 9,161,971 | 11.52× | 1.71× |
| e | 56,075,274 | 67,777,957 | 7.15× | 1.71× |
| Tic-tac-toe | 60,205,920 | 121,956,286 | 17.40× | 4.35× |

The one-time Forth system build took 173,788,281 PAL cycles.
All three languages use the same timing boundary, from entering RUN
until the next KERNAL keyboard wait. Forth returns to its own prompt
via `quit`. Its run time includes unpacking the saved system and
starting the interpreter. On macOS and Ubuntu the cycle counts agreed.

### Turbo Macro Pro assembly comparison

Download the [September 2006 Turbo Macro Pro 1.2 ZIP from Style](https://style64.org/release/turbo-macro-pro-sep06-style).
Run the optional test from the repository root, using the path to that ZIP.

```sh
python3 tests/turbo.py ~/Downloads/Turbo_Macro_Pro_Sep06_c64-STYLE.zip --output games/turbo
./ntv64 games/turbo/ttt.d64 ttt
```

The test uses the unexpanded C64 version. It enters each listing from
`tests/turbo/` through the keyboard buffer, saves the editor's binary
source as `SRC`, then starts a fresh machine and reloads it. Both editor
sessions use the emulated 1541. TMP assembles to disk in two passes.
A third process loads the saved executable and verifies the output.
Omit `--output` for temporary disks. Otherwise use a new directory and
keep its four images local because they include the assembler.

To inspect a listing, launch `NTV64_1541=1 ./monitor/monitor games/turbo/sieve.d64`.
Enter `LOAD"TMP *",8,1` then `SYS32768`. Use the C64 back-arrow key
immediately left of 1, then L, then enter `SRC` and press Return.
Back-arrow followed by 5 assembles to a new filename. See the
[TMP editor commands](https://turbo.style64.org/docs/turbo-macro-pro-editor).

| Program | Assemble and save cycles (approx.) | Run cycles | Speedup over BASIC | Speedup over cc64 |
|---|---:|---:|---:|---:|
| Hello World | 4,640,576 | 23,295 | | |
| Sieve | 6,048,768 | 537,936 | 196.25× | 9.99× |
| e | 5,792,726 | 6,239,737 | 77.72× | 6.34× |
| Tic-tac-toe | 7,136,899 | 2,442,549 | 868.74× | 11.48× |

Assembly timing starts with the assemble-to-disk command after source
reload and stops when the test sees the completion prompt. Execution
uses the same RUN-to-keyboard-wait measurement as above. The handwritten
versions use byte arrays and specialized arithmetic. Sieve advances
the starting square by addition, e divides by repeated subtraction,
and tic-tac-toe stores its bounds in arrays indexed by search depth.
These results describe the particular implementations on emulated PAL
hardware. macOS and Ubuntu produced identical counts.

## CPU memory banking

The 6510 data direction register ($0000) and port ($0001) select all
eight standard memory maps without a cartridge. The low three bits
control LORAM, HIRAM and CHAREN. Input pins on these lines read high.
Bits 3, 6 and 7 retain their last driven levels when switched to input.
The emulator does not model charge decay on these pins.

The CPU reads its internal registers at $0000 and $0001. On a CPU
write, the RAM beneath the register captures the byte on the VIC-II
bus during the first half of that clock. The VIC-II and REU access
those physical RAM bytes directly. For example, a sprite at address
zero displays the captured bytes in its first row. The PAL and NTSC
tests cover writes during sprite pointer, refresh, idle and bitmap
fetches, plus an REU swap that leaves the CPU port unchanged.

| Low bits | $A000–$BFFF | $D000–$DFFF | $E000–$FFFF |
| --- | --- | --- | --- |
| 000 or 100 | RAM | RAM | RAM |
| 001 | RAM | Character ROM | RAM |
| 010 | RAM | Character ROM | KERNAL |
| 011 | BASIC | Character ROM | KERNAL |
| 101 | RAM | I/O | RAM |
| 110 | RAM | I/O | KERNAL |
| 111 | BASIC | I/O | KERNAL |

Writes to a visible ROM go to the underlying RAM. Writes to visible I/O
go to the devices. A BASIC PRG beginning with SYS can include a binary
payload through $FFFF. The loader writes it to physical RAM without
triggering hardware registers. Restore the normal map before returning
to BASIC. With the KERNAL hidden, programs must supply their own interrupt
vectors or keep interrupts disabled.

With I/O visible, the VIC-II registers repeat every 64 bytes from
$D000 through $D3FF. The unused registers at $D02F through $D03F
and their mirrors read as $FF. Unconnected bits in $D016, $D018
and the VIC color registers read high. For example, setting the
border to color 5 makes $D020 read back as $F5.

Color RAM at $D800 through $DBFF stores only the low four bits.
The high four bits on a CPU read come from the VIC bus during the
first half of that clock. The same bus supplies all eight bits of
an undriven IO1 or IO2 read. The firmware-free tests compare these
reads with x64sc 3.9 in text, bitmap and extended-color modes on
PAL and NTSC, with video capture both enabled and disabled.

Run `python3 tests/banking.py` after building the CLI to exercise the
memory maps, writes beneath ROM, execution across a bank boundary,
BRK and raster interrupt vectors, and return to BASIC.

## CIA timers and the BASIC clock

Both 6526 chips have 16-bit timers A and B. Programs can read a live
counter, set its reload latch, force a load, start or stop it, and select
one-shot or continuous operation. Timer B can count Timer A underflows.
The timers support pulse and toggle output on PB6 and PB7. Reading the
interrupt control register acknowledges the pending sources. CIA1 drives
IRQ and CIA2 drives edge-triggered NMI. Set `NTV64_CIA=6526` for the
original chip's extra clock of interrupt delay. The default keeps the
shorter delay. Both models track pending counts after a stop, delayed
force loads and latch writes on the reload clock. Timer B decrements
two clocks after a timer A underflow in cascade mode. A taken branch
that stays on the same page polls for NMI and CIA timer IRQ before its
last clock. CLI, SEI and PLP use the previous interrupt mask for the
poll. An NMI during BRK can redirect the vector while leaving the
software interrupt flag set in the stacked status.

The PHI2 timer tests cover startup with and without force load, reload
timing, and the interrupt control register. A separate CIA1 probe uses
24 one-shot settings and checks the return address saved on IRQ entry
against x64sc. This distinguishes an interrupt arriving on the last
clock of an instruction from one the CPU has already sampled.

An NMI arriving before IRQ vector selection can redirect the interrupt
without another stack frame. In serial output mode, Timer A clocks the
byte transfer and completion sets bit 3 in the interrupt control register.
The transmitter buffers one additional byte. In input mode each rising
CNT edge samples SP, most significant bit first. After eight bits the
receiver updates SDR and sets interrupt bit 3. Reading SDR leaves the
interrupt pending until the program reads the interrupt control register.

Set `NTV64_CIA_CABLE=1` to connect CIA1 and CIA2 through a virtual
user-port cable in either frontend. Configure one CIA for serial output
and the other for input. Use $DC0C and $DD0C to send and receive.
The default leaves the chips disconnected. The cable connects the two
emulated chips only. It does not access host serial devices or model
electrical contention when both ends drive the pins.

The KERNAL detects PAL at startup and programs CIA1 Timer A to update
the BASIC jiffy clock. TI measures emulated time. For elapsed host time
when benchmarking an unthrottled program, use a command such as
`time ./ntv64 sieve.bas`. The CPU and timers pause together while the
host waits for input at READY. The monitor keeps running when a SYS
program returns to READY with raster interrupts enabled.

Run `python tests/timers.py` after building the CLI. It tests the counters
directly and runs a generated machine-code PRG that installs interrupt
handlers in RAM, checks timer readback, chains B to A and verifies that
CIA2 can interrupt with ordinary IRQs disabled.

CIA timing is approximate at instruction boundaries. External CNT pulses
and some internal pipeline delays are not modeled. Both CIA time-of-day
clocks count 50 Hz pulses in emulated time. CRA bit 7 selects five or
six pulses per tenth. Reading hours latches the clock until a tenths
read. Writing hours stops it and writing tenths starts it. Set CRB bit 7
to write the alarm instead. An alarm match sets interrupt source bit 2.

## PAL display timing

The [VIC-II timing reference](https://www.cebix.net/VIC-Article.txt)
describes how the display takes the bus on bad lines. The emulator latches
display enable on line $30. On lines $30 through $F7 matching the low
three bits of $D011, the CPU pauses on its first read from cycle 12
through 54. Writes can finish during the three warning cycles before
the 40 display fetches. The raster and CIA timers continue advancing.
A stream of NOPs loses 1,075 CPU clocks per frame at a fixed scroll
setting with the display enabled.

Run `python tests/raster.py` to check the eight scroll offsets, display enable
latch, read and write timing, CIA readback and two raster interrupts that
split the image into three color bands. The scrolling shooter test checks
that bus stalls actually occur during play while the score stays fixed.

Sprite DMA checks the enable bits and Y positions on PAL cycles 55 and
56. Each active sprite claims two CPU clocks for its data, starting at
cycle 58 for sprite 0 and wrapping into the next line for sprites 3–7.
The three warning clocks can overlap earlier fetches. A stream of reads
loses five clocks for one sprite or 19 clocks for all eight on a line.
Vertical expansion repeats rows for 42 fetch lines instead of 21.
The raster test covers each slot, overlapping requests, late enables and
bad lines. The scrolling game reports sprite stalls separately.

### VSP, FLI and line crunch

Build both standalone PAL probes with `python3 games/dma.py`. Start one
at a time and reset to exit.

```sh
./monitor/monitor games/vsp.prg
./monitor/monitor games/fli.prg
```

The Python raster tests compare 10 flexible line distance programs
(1 to 64 delayed lines) and 20 mid-line $D011 changes against PAL
6569R3 captures from x64sc 3.9. The latter switch from bitmap to text,
extended color, an invalid mode or another scroll position and restore
the original mode one line later. The sprite crunch tests exercise
all eight sprite slots before, on and after the critical cycle.

The same 20 mode and scroll probes also run against 8565 captures.
On this revision both edges of the bitmap and extended-color bits
take effect four dots into the store. Twelve $D016 timing probes per
revision compare the full 384-pixel width, including both side borders.

The collision probes move two overlapping sprites across 16 X positions
and read $D01E or $D01F twice, eight clocks apart, at two start times.
On each revision all 64 first reads match x64sc 3.9. Sixteen second
reads differ. Clearing the latch four dots earlier reproduces x64sc
but fails the spritevssprite diagnostic, which also fails in x64sc
on both revisions. The tests record both results and retain the
end-of-read clear pending confirmation on physical hardware.

The Python raster tests also generate 112 temporary programs that use
INC or DEC on $D011. They vary the instruction timing and enable zero,
one, two or eight sprites to test overlapping DMA. Each test compares
the active screen with a stored hash from VICE 3.9 x64sc on PAL 6569R3.
Eight additional programs advance horizontal fine scrolling once per
frame. They compare eight consecutive frames each, including the
leftmost pixels before the first bitmap byte reaches the display.
Another 40 programs move writes to $D016 across both borders and writes
to $D01B, $D01C, $D01D and $D027 across two overlapping sprites. Each
runs on both PAL models. The tests compare the final 320×200 pixels,
including sprite priority and border masking, with x64sc reference hashes
and check both sprite collision registers.
These checks run in `python3 tests/regress.py` without installing VICE.

In the **VSP** probe, a write to $D011 on cycle 22 of line 51 starts
screen fetches eight cells late. Look for the black gap at the top left.
Only 32 cells are fetched on that line, so later rows start eight cells
earlier in memory. This emulates the visible effect. It does not simulate
the RAM corruption possible on some physical C64s.

The **FLI** probe switches among eight screen matrices at $4000–$5FFF
over a single high-resolution bitmap at $6000. Starting on line 52
it writes YSCROLL on cycle 14, after the VIC has sampled its row counter.
This changes colors every scanline while the bitmap advances. The pale
24-pixel stripe on the left is expected. During the three clocks of
bus handover, the VIC gets $FF instead of the screen byte. In modes
using color RAM the low nibble comes from the pending opcode for these
ordinary stores. The last fetch-eligible PAL line is 247.

The opposite timing trick, **line crunch**, cancels a scheduled fetch
after the VIC has entered display state. It can advance the video
counter by 40 while displaying the previous matrix contents.

`python tests/raster.py` checks CPU stalls and matrix data at 54 write timings,
cancellation across the line boundary, and eight complete active images
per demo. Reference hashes use VICE 3.9 x64sc, PAL 6569R3, unfiltered,
with a 320 by 200 crop starting at (32,35) in its 384 by 272 output.
Hash the C64 palette indices in row order, one byte per pixel. The same
crop starts at (32,36) in ntv64. See sections 3.14.3–3.14.6 of the
[VIC-II timing reference](https://www.cebix.net/VIC-Article.txt).

### Extended background color mode

Run `python3 games/ecm.py` and `./monitor/monitor games/ecm.prg`.
Each column shows the same letters on a different background. The top
two bits of the screen code select $D021 through $D024. The remaining
six bits select one of 64 glyphs. In the central stripe the program
turns on multicolor mode, then bitmap mode, then turns multicolor off.
With ECM active, all three combinations produce black pixels on lines
102 through 149. The foreground mask still controls sprite priority
and collisions. See the [VIC-II graphics modes](https://www.cebix.net/VIC-Article.txt),
sections 3.7.3.5 through 3.7.3.8.

The PAL raster test checks every active pixel over eight frames. To
compare on hardware, load the generated PRG with secondary address 1
and enter `SYS 49152`. Reset to exit.

### Sprite crunch and data fetches

Run `./monitor/monitor games/crunch.prg` to compare three copies of
one 64-byte sprite. The cyan saucer is 21 lines tall. The green sprite
uses vertical expansion for 42 lines. The yellow sprite starts expanded,
then the program clears its expansion bit in $D017 on cycle 15 of line
112. This changes the starting byte of its next row from 0 to 1. The
six-bit counter wraps before reaching the normal stopping value, so
the result spans 43 lines. Reset with Command+R or Ctrl+R. Run
`python3 games/crunch.py` to rebuild the demo.

Each PAL sprite slot uses four successive half-clocks to fetch the pointer
and three data bytes. The running monitor loads the three bytes together
into a 24-bit shift register. Counting from dot 0 of the pointer clock,
the sprite holds its last pixel at dot 3, stops at dot 10 and reloads
at dot 12. X matches resume at dot 15. Drawing and collision detection use the
same stream of dots. An X write before the match can move the sprite
or miss the beam. Once output starts, changing X cannot move or replay
that row. The PAL X counter wraps from 503 to 0, so values 504 through
511 never match. Paused BASIC still uses a snapshot of sprite RAM.
The [VIC-II reference](https://www.cebix.net/VIC-Article.txt) describes
the special cycle-15 counter update in rule 7a of the sprite timing section.

`python tests/raster.py` checks writes on cycles 14, 15 and 16, all eight
slots, a screen page change between fetches, counter wrap and
termination. It also compares every sprite pixel of the demo against
the source bytes for eight consecutive frames.

### Mid-scanline color bars

Run `./monitor/monitor games/raster.prg` for an animated example. The demo
turns off the text display, waits for the PAL frame boundary and writes
seven colors to the border register $D020 during each 63-clock line.
The pattern scrolls up one row per frame. Press Command+R or Ctrl+R to
reset. Rebuild the PRG with `python3 games/raster.py`.

The monitor draws up to the beam position before a video register change,
a VIC bank change, a color RAM write or a write to display RAM in the
active bank. A collision register read also draws the preceding pixels
before clearing its latch. The collision is readable one clock after
the shifter produces the overlapping pixels. Acknowledge the separate
interrupt flags by writing $04 for sprite collisions or $02 for
sprite/background collisions to $D019. PAL timing uses eight dots per clock, with
the X coordinate starting at 404, wrapping at 504 and reaching the
40-column picture at 24. A register write affects the eight-dot group
associated with its final CPU clock. The monitor presents complete
frames, including borders, whether or not
the program uses raster IRQs. At READY it shows live memory for editing
and cursor blink.

`python tests/raster.py` checks the horizontal boundaries of color and scroll
changes, overlapping sprites, collision reads, and consecutive demo frames.

### Open borders and graphics fetches

Run `./monitor/monitor games/borders.prg` to see the color bars cross
the left and right edges in the normally closed top border. The blue
background also extends through the bottom border. Press Command+R or
Ctrl+R to reset. Rebuild the demo with `python3 games/borders.py`.

The same script builds eight sprite probes. Run
`./monitor/monitor games/mux71.prg` to see sprite 7 in the open right
border and four more times in the playfield. The first digit selects
sprite 4 through 7. The second selects the left (0) or right (1) edge.
The raster suite compares eight complete frames of each probe with
the shared 384 by 271 pixel area of x64sc 3.9 PAL 6569R3.

The demo changes the row count on line 248 to miss both bottom border
comparisons. It then switches from 40 to 38 columns in PAL cycle 56,
after the narrow closing edge and before the wide one. Restoring 40
columns on cycle 62 keeps the border open into the following line.
The monitor tracks both border flip-flops and draws sprites in exposed
areas. Idle graphics use the VIC bank’s final byte in standard text mode.

The [PAL VIC-II timing diagrams](https://www.cebix.net/VIC-Article.txt)
describe the separate matrix and graphics accesses. On a bad line the
VIC fetches screen and color data into a 40-cell buffer starting at
cycle 15. Graphics fetches start on cycle 16, twelve dots before output.
Text and bitmap bytes already fetched survive later memory writes.
Horizontal fine scroll controls when the next byte enters the shifter.

`python tests/raster.py` checks adjacent clock values around the two horizontal
comparisons, vertical openings, sprites, idle data, glyph and color RAM
writes, and synchronization of the demo across frames. It also checks
each sprite fetch phase, X writes on either side of a match, and the
last blocked and first available X matches during reload.

### Automatic PAL and NTSC selection

Both frontends choose a video standard at startup. The monitor shows
it in the title bar. At the BASIC prompt, `PRINT PEEK(678)` reports 1
for PAL or 0 for NTSC. Selection uses the first applicable rule.

1. An explicit `NTV64_VIC` model wins. Unset it or use `auto` for detection.
2. A personal entry in the text file named by `NTV64_VIDEO_DB` wins over
   the built-in tables.
3. The built-in tables identify the tested PAL release of Raid on Fort
   Knox Deluxe and single-standard cartridge ROMs from MAME. Matching
   uses file size and CRC32. For MAME, the emulator checks ROM banks
   in order, excluding CRT headers and mirrored bytes.
4. The filename can contain `(NTSC)`, `[NTSC]`, `(PAL)` or `[PAL]` in
   any letter case. Directory names are ignored.
5. Unknown files, conflicting tags and startup without a file use PAL.

For example, `./monitor/monitor "My Game (NTSC).prg"` selects NTSC
unless a higher-priority rule applies. Disk swaps leave the running
machine alone. Command+Shift+R on Mac or Ctrl+Shift+R elsewhere changes
standards for this session and performs the same cold reset as Ctrl+R.
Cartridges reboot and disks remain mounted. Reload standalone programs
after a reset. The shortcut does not change your database.

#### Personal video database

Generate entries from your own files, then point either frontend at
the database. The emulator reads it offline without Python.

```sh
python3 video-db.py NTSC "My Game.prg" > "$HOME/ntv64-video.txt"
python3 video-db.py PAL "Another Game.d64" >> "$HOME/ntv64-video.txt"
export NTV64_VIDEO_DB="$HOME/ntv64-video.txt"
```

In PowerShell use `python video-db.py NTSC game.prg | Out-File -Encoding ascii video.txt`
and `$env:NTV64_VIDEO_DB=(Resolve-Path video.txt).Path`. Each row has
the whole file's decimal byte count, hexadecimal CRC32 and uppercase
standard, for example `174848 bc2f66b4 PAL`. The first matching row wins.
Blank lines and lines beginning with # are ignored. Files up to 4 MiB
are fingerprinted. Renames preserve matches. Saving changes to a disk
image can change its checksum.

The [MAME cartridge metadata](https://github.com/mamedev/mame/blob/master/hash/c64_cart.xml)
is CC0-1.0. To regenerate the compiled table from a local XML copy,
run `python3 import-video.py c64_cart.xml > video-carts.hxx` and rebuild.
Only entries explicitly marked PAL or NTSC with a single ROM in the
roml area qualify. Cartridge hardware support still applies. Games tested
on both standards remain eligible for filename selection.

### VIC-II timing options

For NTSC, run `NTV64_VIC=6567R8 ./ntv64` or
`NTV64_VIC=6567R8 ./monitor/monitor`. In PowerShell set
`$env:NTV64_VIC="6567R8"` before launching. This selects 65 clocks per
line, 263 lines per frame, a 1,022,727 Hz machine clock and 60 Hz CIA
mains input. The SID and 1541 synchronization follow the machine clock.
BASIC reports `PEEK(678)` as 0. The monitor keeps the same window size
and pads the lower border. The older 64-clock NTSC chip is unsupported.
The game suite selects the appropriate model for each checkpoint.

Run `python3 tests/raster.py` with local firmware to check NTSC video
against 511 VICE 3.9 x64sc references. Each generated program must match
for three consecutive frames. The reference area is 384 by 200 pixels
starting at (0,23) in an unfiltered 384 by 247 capture. It includes
both side borders. The tests vary sprite priority, multicolor mode,
X expansion, color and border timing. They also move sprites across
the beam, change shared colors and pulse the screen width selector
near the right border. Another 56 cases switch between 24 and 25 rows
and 75 cancel sprite Y expansion during display. Nine cases reuse two sprite
channels at three heights in a single frame. Twelve cases enable
sprites or vertical expansion on clocks 53 through 58. A clock 56
sprite enable misses the expansion test and gives sprite 0 too little
warning to fetch its first byte. The suite also checks 180 timed
INC/DEC writes to YSCROLL, 27 bitmap mode switches, six vertical
delays and one full-screen FLI bitmap with a new matrix on each line.

The firmware-free tests check CIA 2 bank changes during a bitmap fetch
on PAL and NTSC. Switching between banks 1 and 2 exposes one byte
from bank 3. Releasing a single low bank pin through $DD02 delays
the change by one fetch. Stores into zero page and the stack page
also respect bytes already fetched by the VIC.

The sprite DMA tests time writes to sprite pointers, sprite data,
the screen base and both CIA 2 bank registers across all eight slots.
They check 1,536 combinations on PAL and NTSC with single and adjacent
sprites. An INC or DEC can finish one clock later than STA before the
CPU stalls because its last two bus cycles are writes.

The firmware-free raster tests also sweep all eight sprites through
X=256..511 against two sets of four fixed positions. The 73,728 collision
samples cover standard, multicolor and double-width sprites. They
include X=384..391, where the 6567R8 repeats the comparison and DMA
can block either opportunity. Light pen tests cover all 65 clocks.
Another 16,384 reads of $D012 check sprite DMA across the NTSC frame
boundary with Y expansion on and off. Sprite Y values 0 through 6
can match lines 256 through 262 before the counter wraps.
The reuse tests change two active sprites' Y positions before wrap
and compare reads of both the raster and collision registers with VICE.

Collision IRQ tests check the return address on the CPU stack with
execution continuous and with a host return after every instruction.
They vary the overlap position one pixel at a time on PAL and NTSC.
On NTSC they also enable raster and CIA 1 timer interrupts alongside
the collision request to check which instruction gets interrupted.

On PAL and NTSC the CPU can still read the previous raster number on
the first clock of line zero. Tests check both raster registers and
interrupt acknowledgement across that boundary. They also write the
raster target through $D011 and $D012 during display and with rendering
off. A new match sets the interrupt flag even if masked. Changing both
the target and line together while they still match keeps an
acknowledged interrupt cleared.

The NTSC probes start synchronizing at line 249. Each failed pair of
raster reads takes 129 clocks, moving the next attempt one clock earlier
over two lines. This keeps the register changes on the intended scanline
even with only seven lines above raster 255. The cycle 56 test opens
the side border and checks that the final hires bitmap cell supplies
the background color on both sides of the line break.

The default is the MOS 6569. To try the later MOS 8565 timing, run
`NTV64_VIC=8565 ./monitor/monitor games/crunch.prg` from the repo root.
The command-line emulator accepts the same environment variable.

All PAL models use 63 clocks per line and 312 lines per frame. Counting
from dot 0 of a CPU write cycle, sprite priority and horizontal expansion
change at dot 2. Sprite X takes effect at the next clock. Sprite multicolor
mode changes at dot 3 on the 6569 and dot 2 on the 8565. Sprite color
changes reach the display four dots before border color changes.
On the 8565 the first affected dot turns light gray if the pixel
selects the written register, even when writing the same value.

These timing choices follow the
[VICE cycle renderer](https://github.com/VICE-Team/svn-mirror/blob/main/vice/src/viciisc/vicii-draw-cycle.c).
The CPU still groups accesses by instruction. All models share a base palette.

### Light pen and PAL hardware probe

Run `./monitor/monitor games/lightpen.prg` and left-click the screen.
One click schedules a pulse at the next visit to that point, including
when the TV cabinet is hidden. A center click reads X=$5C and Y=$97.
X counts pairs of dots. Y wraps at 256. At the BASIC prompt the clock
is paused, so a click takes effect when emulation resumes.

CIA1 PB4 shares the pen input with joystick 1 fire. A falling edge samples
the beam on the next clock. Only the first trigger per frame latches
$D013/$D014. Holding PB4 low across the frame boundary gives $D1,$00.
Bit 3 in $D019 records the interrupt and $D01A enables its delivery.
Write 8 to $D019 to acknowledge it. The early `NTV64_VIC=6569R1`
model raises this interrupt only on the held-low frame retrigger.
The 8565 PB4 latch reads one X unit earlier than the 6569 for the same
clock. See [VICE light pen timing](https://github.com/VICE-Team/svn-mirror/blob/main/vice/src/viciisc/vicii-lightpen.c).

For a hardware comparison, transfer `games/lightpen.prg` to a PAL C64
disk as LIGHTPEN. Leave joystick port 1 empty for the PB4 test.
Use `LOAD"LIGHTPEN",8,1` then `SYS 49152`. The program drives PB4
itself. Photograph the first two rows and record the VIC chip marking.
Reset to exit. Rebuild with `python3 games/lightpen.py`.

| Reading in hex | X | Y | IRQ bit 3 |
| --- | --- | --- | --- |
| PB4 EDGE | 46 on 6569 and 6569R1, 45 on 8565 | 28 | 08, or 00 on R1 |
| HELD LOW | D1 | 00 | 08 |

The probe synchronizes using two raster reads 62 clocks apart, then
drives PB4 on cycle 30 of line 40. These readings match VICE 3.9 x64sc
on its three PAL models. Physical hardware confirmation is still open.
LIVE keeps
the latest coordinates and leaves any live interrupt flag set until reset.

### Optional PAL display filter

Use `NTV64_PAL=1 ./monitor/monitor games/crunch.prg` to try the filter.
It reduces chroma bandwidth more than luma and averages the color
differences with the preceding scanline, approximating a PAL receiver
delay line. The filter affects the screen only. It does not simulate
the RF carrier, dot crawl, phosphor persistence or light pen sensitivity.
Omit the variable for the original sharp image.

## Implementation and scope

The CPU and support headers come from David Lee's
[ntvao at 35662a8](https://github.com/davidly/ntvao/tree/35662a8) under CC0.
The adapted core protects BASIC and KERNAL ROMs and replaces
Apple-1 I/O with callbacks for the revision 3 KERNAL. Reset runs the ROM
memory test. The host supplies text input and RUN/STOP. The ROM handles BASIC, tokenization, line editing and scrolling.

This version targets BASIC with 38911 bytes free. The monitor paces loaded
PRGs at PAL speed even before sound starts. Other programs run
unthrottled until the first nonzero SID write. Both frontends then
follow the audio clock until reset.
The CPU can read character ROM through the $01 CHAREN bit. The monitor
supports RAM fonts, standard and multicolor characters and bitmaps,
and eight sprites. CIA2 selects the VIC bank. Writes under BASIC and
KERNAL ROM are visible to the VIC. Fine scrolling uses the low three bits of $D016 and $D011
with 38/40-column and 24/25-row borders. The running monitor tracks
the row counter and latched screen data. Each sprite can use
single-color or multicolor mode with horizontal and vertical expansion.
The monitor captures backgrounds, sprites and collisions as the beam advances.
The command-line frontend samples collisions once per frame when raster
interrupts are disabled. Raster reads
use PAL timing (312 lines of 63 cycles). The monitor maps two sets of
keys to the active-low joystick inputs on CIA1. Both CIAs have time-of-day clocks.
Cycle-accurate CIA and raster timing, physical gamepads, tape and full 1541 hardware emulation
remain unimplemented. See the D64 section for disk support. Other hardware polling can still stall. Keep source listings on the host. Reset and quit lose edits.

## Undocumented 6510 instructions

The CPU implements 93 undocumented opcodes and the 12 JAM encodings.
JAM stops instruction execution until reset. Unstable instructions use a
deterministic model, including a $EE constant for XAA and immediate LAX.
Results can differ on physical chips.

Run `python tests/opcodes.py` to check 151 documented and 93 undocumented
opcodes against 2,440,000 [NMOS 6502 test cases](https://github.com/SingleStepTests/65x02/tree/2f6980a2d95757486c7bee24355c360e40e2a224/6502/v1).
Pass an optional cache directory as the first argument. The harness compares final
registers, flags, listed memory and total cycles. Individual bus accesses
are outside its scope. Separate tests check each JAM and recovery on reset.

`python tests/scroll.py` also plays a temporary variant of the scrolling shooter.
It checks that LAX and AXS execute repeatedly in the sprite sorting loop
while the player moves and fires. To play that variant yourself, run

```sh
python3 tests/scroll-opcodes.py /tmp/sort.prg
./monitor/monitor /tmp/sort.prg
```
