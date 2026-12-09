@echo off
setlocal
echo Building SystemMemoryManager.exe v8.9.1 (Pure C++23 x64, Static Standalone)...
windres res\app.rc -O coff -o res\app.res
if errorlevel 1 goto :err
g++ -O2 -std=c++23 -Wall -Wextra -Wno-cast-function-type -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 ^
    src\main_gui.cpp src\ntapi_cleaner.cpp src\authority.cpp src\config.cpp src\telemetry_hw.cpp res\app.res ^
    -o SystemMemoryManager.exe ^
    -municode -mwindows -static -static-libgcc -static-libstdc++ ^
    -lcomctl32 -lgdi32 -luser32 -lshell32 -ladvapi32 -lpsapi -luxtheme -ldxgi -liphlpapi -ldwmapi -lpdh -lole32 -lmsimg32 -lgdiplus -lversion
if errorlevel 1 goto :err
echo Build succeeded: SystemMemoryManager.exe
exit /b 0
:err
echo Build failed!
exit /b 1
