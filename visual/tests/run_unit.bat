@echo off
setlocal enabledelayedexpansion
rem Run from anywhere. Builds and runs every unit test with g++ (no Win32 APIs needed).
cd /d "%~dp0.."
if not exist build\unit mkdir build\unit
set FAILED=0
for %%t in (tests\unit\*.cpp) do (
    g++ -std=c++17 -O1 -g -Isrc -I..\audio\include %%t -o build\unit\%%~nt.exe
    if errorlevel 1 (
        echo %%~nt: BUILD FAILED
        set FAILED=1
    ) else (
        build\unit\%%~nt.exe >nul
        if errorlevel 1 (
            echo %%~nt: FAILED
            set FAILED=1
        ) else (
            echo %%~nt: ok
        )
    )
)
if "!FAILED!"=="1" (
    echo SOME TESTS FAILED
    exit /b 1
)
echo ALL UNIT TESTS PASSED
