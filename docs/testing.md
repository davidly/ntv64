# Testing and benchmarks

[Back to ntv64](../README.md) · Run commands from the repository root.

## Regression suite

Run the same Python 3 commands from the repository root on Windows,
macOS and Linux. Substitute `python3` where needed. Windows uses the x64
developer prompt and `SDL2_DIR` in the [build instructions](../README.md#build-and-test). The scripts use the Python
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

For `--games` and `--all`, prepare the [sample disk](storage.md) and [game files](games.md).
The runner downloads the thirty pinned games and The Queen’s Footsteps
if missing. It uses temporary copies for save tests. VICE, GEOS and native
compiler benchmarks take separate external inputs. Run their individual
commands in this guide and the [GEOS instructions](storage.md#geos-64).

The first vector run downloads about 1.1 GiB to
`~/.cache/ntv64/6502-2f6980a`. Pass `--cache PATH` to select another
directory and enable the vector tests. You can combine `--games` with
`--opcodes` or `--cache PATH`.

### Game hashes

`python3 tests/hashes.py` plays every PRG, D64 and CRT in `games/extras`
headlessly for 1,500 frames with scripted joystick input. It compares
hashes of the video frames, memory and sound with `tests/hashes.txt`.
Programs run in PAL and NTSC, disks with the host loader and the 1541 ROM.
A mismatch names the part that changed. It also fails on a crash or timeout
and lists programs that reach READY or jam the CPU. The `--games` and
`--all` suites include this check.

* Pass files or directories to test your own collection. Unknown games are
  reported as new and do not fail the run. The reference is keyed by file
  contents and stores no game data.
* After reviewing an intended change, record it with `--update`. Use
  `--reference PATH` to keep a private collection's results elsewhere.
* A matching hash shows that behavior is unchanged, not that it is correct.
  Look at a new game before relying on its reference.
* Use `--no-sound` if another compiler or CPU rounds the filter differently.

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
