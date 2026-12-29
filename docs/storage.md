# Disks, cartridges and RAM expansion

[Back to ntv64](../README.md) · Run commands from the repository root.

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

To build the optional sample disk, supply the PRGs in the [game guide](games.md) in
`games/` as `scroll.prg`, `snake64.prg`, `t2048.prg`, `space-shooter.prg`,
`space-shooter-15.prg` and `rocketlnd.prg`. Build the intro with
`./games/bitmap/build.sh` (ACME and Python 3), then run
`./games/build-disk.sh` with cc1541 installed.
Run `python tests/disk.py` after building the CLI to check the disk reader,
secondary loads and a complete monitor launch through BASIC.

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

[tests/vice.txt](../tests/vice.txt) lists the selected cases and their cycle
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
