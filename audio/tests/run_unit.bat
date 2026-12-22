@echo off
setlocal enabledelayedexpansion
rem Builds and runs the audio module tests with g++. Run from anywhere.
cd /d "%~dp0.."
if not exist build mkdir build
set FAILED=0
rem miniaudio implementation is large: compile it once
g++ -std=c++17 -O1 -pthread -isystem third_party\miniaudio -c src\miniaudio_impl.cpp -o build\miniaudio_impl.o
if errorlevel 1 (
    echo miniaudio: BUILD FAILED
    exit /b 1
)
for %%t in (tests\*_test.cpp) do (
    g++ -std=c++17 -O1 -g -pthread -Iinclude -Isrc -isystem third_party\miniaudio %%t src\audio.cpp src\ambience_mixer.cpp src\spatial_processor.cpp src\miniaudio_audio.cpp build\miniaudio_impl.o -o build\%%~nt.exe
    if errorlevel 1 (
        echo %%~nt: BUILD FAILED
        set FAILED=1
    ) else (
        build\%%~nt.exe >nul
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
echo ALL AUDIO TESTS PASSED
