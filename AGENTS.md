# ntv64 project handoff

The CLI and SDL2 monitor share the CPU and device code. Start with README.md.
The optional 1541 CPU time-shares the emulation thread. Changes to CPU timing
can affect both raster effects and disk transfers.

## Windows and Ubuntu validation, 2026-12-27

The previous macOS handoff recorded passing firmware-free CI on Windows,
Linux and macOS and real-ROM core checks on macOS and Ubuntu. Local testing
of the emulator at 4bb76c8 with the updated tests passed on both systems below.
All four ROMs matched `roms/SHA256`.

* Windows x64, VS 2022 17.14, Python 3.12 and SDL 2.32.10. Follow README.md
  for setup-sdl.ps1 and SDL2_DIR. Use the x64 developer prompt.
* Ubuntu 22.04 under WSL2, GCC 11.4, Python 3.10 and SDL 2.0.20.

Run `python tests/regress.py --ci` without firmware or `python tests/regress.py`
with local ROMs. Use `python3` on Unix. Add `--games` or `--opcodes` for
the optional suites. `--all` runs all four groups. See README.md for the
required local files, downloads and separate VICE and native toolchain tests.

Both systems passed the BASIC and GETIN checks, 161 CPU cycle checks,
42 banking checks, CIA timers, the keyboard matrix and clickable keys,
PAL raster and light pen demos, and temporary disk exchanges between
host and 1541 ROM mode. SDL disk recordings from both frontends measured
440 Hz for triangle, saw and pulse and passed noise and release checks.

The release monitor passed `--smoke` on the native desktop and WSLg.
It also ran `sound.bas` without playback warnings. Temporary instrumented
builds reached READY using WASAPI on Windows and PulseAudio on WSLg.
Window-directed Win32 and X11 events toggled F11 from 1500 by 1418 to
3840 by 2160 and back. With `keyboard.bas`, F12 enabled matrix mode,
A lit and cleared the matching cell, focus loss released a held key,
and holding Escape then pressing F12 restored text entry. The WSLg
on-screen A click also lit the grid. Windows SDL released the synthetic
click early, so the probe verified the switch at button-down and release.
The ROM keyboard tests separately exercised all 64 mouse switches.

Still open for hands-on testing on both desktops are physical typing,
mouse holds and speaker quality. No third-party games, optional full
opcode download or physical PAL hardware comparison were run in this pass.
Next compatibility work can compare the VIC-II probes against real hardware.

Keep ROMs, roms.hxx, executables containing firmware, game files, screenshots
and save images out of Git and CI artifacts. Preserve local files and use
temporary disk copies for save tests. Game tests are optional. See README.md
for filenames and controls.

## PAL video follow-up

After pulling 28cb689, the macOS and Ubuntu VM core suites passed with
the new drive exchange test. On VICE 3.9 x64sc (6569R3), the ECM, border,
sprite crunch and synchronized light pen frames matched after palette
normalization and aligning the visible raster origins (line 16 in VICE,
15 here). For a repeat comparison, load each generated PRG at its stored
address from the BASIC prompt and run SYS 49152. Compare stable frames
with the PAL filter disabled. The ECM generator is games/ecm.py.

The light pen probe now synchronizes before driving CIA1 PB4. The raster
tests cover seven phases each on 6569R3, 6569R1 and 8565, including the
separate horizontal and vertical wraps. Physical PAL readings remain open.
Late YSCROLL now has PAL VSP, FLI and line-crunch checks in tests/raster.cxx.
Run python3 games/dma.py to regenerate the two PRGs locally. The x64sc
comparison used ordinary stores on line 51, cycles 10–63 to start a fetch
and 15 instruction timings around the line boundary to cancel one.
The Python raster runner also generates 112 INC/DEC cases using
games/dma.py. Reference hashes in tests/raster.py use x64sc 3.9 PAL
6569R3 with filtering, double size and double scan disabled. Load the
generated PRG at $C000 at the BASIC prompt, run from $C000, and compare
the 320x200 palette indices at (32,35) after 3,500,000 emulated clocks.
The corresponding ntv64 rectangle starts at (32,36). For animated
scroll probes, capture the next seven frames at 19,656-clock intervals.
Compare frames 13 through 20 in ntv64. Keep sprite enable after
alignment so line 306 cannot interfere with the raster lock.

PAL demo checks
---------------
The optional tests in tests/extras.py use local builds in games/extras.
Keep the PRGs, third-party sources, firmware and VICE captures out of git.
The Cubism builds use clauspruefer/c64_demos at 1ea24549c9379b6de8b3f77536385a4437665f3e,
demos/cubism/part1 (cubism-logo) and part2 (cubism-sine). The Caruso builds
use Fabrizio-Caruso/C64_Multiplexor_C_LIB at bcae0529d9f91621ab6da348e67bdd131d6b64b6,
many_sprites_test, raster_split_test and sin_scroller_test (caruso-many,
caruso-split and caruso-sine). Both Cubism parts and caruso-sine call a
local triangle sweep instead of the original player. The counter addresses
and timing depend on these specific builds. Stock releases are unsuitable.

The reference is x64sc 3.9 PAL 6569R3, starting at $080d after loading
at the BASIC prompt. Capture at line 300 of frames 254 through 261.
Compare palette indices in rows 16 through 286, skipping the first
ntv64 row and last VICE row. Keep one fixed launch offset per program.
The IRQ test covers instruction boundaries near raster compare. The
XSCROLL test checks glyph starts on both sides of a clock 24 write.
