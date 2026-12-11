@echo off
setlocal enabledelayedexpansion
rem Run from the project root. Collects every .cpp under src\ except the POSIX platform file.
rem info.o is expected in the project root. Output: build\matrix.exe

set SOURCES=
for /r src %%f in (*.cpp) do if /i not "%%~nxf"=="platform_posix.cpp" set SOURCES=!SOURCES! "%%f"

if not exist build mkdir build

g++ -O3 -s -std=c++17 -finput-charset=UTF-8 -fexec-charset=UTF-8 -Isrc !SOURCES! info.o -o build\matrix.exe -static -lwinmm
if errorlevel 1 (
    echo Build failed.
    exit /b 1
)
echo Done: build\matrix.exe
