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
  for setup-sdl.ps1 and SDL2_DIR. From the x64 developer prompt run
  `python tests\regress_windows.py` for the full local suite, including
  `m.bat`, `smoke.bat` and the firmware-free tests.
* Ubuntu 22.04 under WSL2, GCC 11.4, Python 3.10 and SDL 2.0.20.
  Run `python3 tests/ci.py` and `./tests/regress.sh`. On either platform,
  the CI script alone works without firmware.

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
for filenames and controls. Run ./tests/regress.sh on Unix with local ROMs.
