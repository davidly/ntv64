@echo off
setlocal
cd /d "%~dp0"
set SDL_VIDEODRIVER=dummy
set SDL_AUDIODRIVER=dummy
python tests\smoke.py || exit /b 1
monitor\monitor.exe --smoke || exit /b 1
python tests\ci.py || exit /b 1
