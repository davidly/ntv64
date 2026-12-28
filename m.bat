@echo off
setlocal
cd /d "%~dp0"
if not exist "%SDL2_DIR%\include\SDL.h" (
    echo Set SDL2_DIR to the extracted SDL2 VC development directory.
    exit /b 1
)
python build-roms.py || exit /b 1
set "arch=%VSCMD_ARG_TGT_ARCH%"
if not defined arch set "arch=x64"
set "flags=/nologo /std:c++17 /O2 /EHsc /DNDEBUG /DNOMINMAX /I."
cl %flags% /I"%SDL2_DIR%\include" ntv64.cxx mos6502.cxx /Fe:ntv64.exe /link /LIBPATH:"%SDL2_DIR%\lib\%arch%" SDL2.lib || exit /b 1
cl %flags% /DMONITOR /I"%SDL2_DIR%\include" ntv64.cxx mos6502.cxx /Fe:monitor\monitor.exe /link /LIBPATH:"%SDL2_DIR%\lib\%arch%" SDL2.lib || exit /b 1
copy /y "%SDL2_DIR%\lib\%arch%\SDL2.dll" . >nul || exit /b 1
copy /y SDL2.dll monitor\ >nul || exit /b 1
cl %flags% /I"%SDL2_DIR%\include" launcher\launcher.cxx /Fe:launcher\launcher.exe /link /LIBPATH:"%SDL2_DIR%\lib\%arch%" SDL2.lib || exit /b 1
copy /y SDL2.dll launcher\ >nul || exit /b 1
