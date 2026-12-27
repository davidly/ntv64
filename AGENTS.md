# ntv64 project handoff

The CLI and SDL2 monitor share the CPU and device code. Start with README.md.
The optional 1541 CPU time-shares the emulation thread. Changes to CPU timing
can affect both raster effects and disk transfers.

## Windows baseline at 2dba18a

GitHub Actions passed on Windows x64 MSVC, Linux and macOS. Firmware-free CI
uses a synthetic echo probe, dummy SDL drivers and hardware tests. The real
ROM core suite passed on macOS and Ubuntu. Native Windows desktop and WSLg
testing with real ROMs remains open.

For Windows validation use an x64 VS 2022 developer prompt with Python 3.
Follow README.md for setup-sdl.ps1 and SDL2_DIR. Run python tests/ci.py
even if firmware is unavailable. With authorized firmware matching roms/SHA256,
run m.bat then smoke.bat. In a real desktop session check `monitor\monitor.exe sound.bas`, F11 entry and exit, F12 matrix input with keyboard.bas, physical
and clickable keys, focus changes and audio. Test WSLg separately if available.
Record which checks were actually run. Next compatibility targets include
VIC-II timing probes and demos.

Keep ROMs, roms.hxx, executables containing firmware, game files, screenshots
and save images out of Git and CI artifacts. Preserve local files and use
temporary disk copies for save tests. Game tests are optional. See README.md
for filenames and controls. Run ./tests/regress.sh on Unix with local ROMs.
