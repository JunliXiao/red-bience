@echo off
rem Builds audio_lab and render_wav on their own (no need to build the whole animation). Run from anywhere.
rem Output: audio\build\audio_lab.exe, audio\build\render_wav.exe
cd /d "%~dp0.."
if not exist build mkdir build
if not exist build\miniaudio_impl.o (
    g++ -std=c++17 -O2 -pthread -isystem third_party\miniaudio -c src\miniaudio_impl.cpp -o build\miniaudio_impl.o
    if errorlevel 1 exit /b 1
)
g++ -std=c++17 -O2 -Wall -Wextra -pthread -Iinclude -Isrc -isystem third_party\miniaudio tests\audio_lab.cpp src\audio.cpp src\ambience_mixer.cpp src\spatial_processor.cpp src\miniaudio_audio.cpp build\miniaudio_impl.o -o build\audio_lab.exe
if errorlevel 1 exit /b 1
g++ -std=c++17 -O2 -Wall -Wextra -Iinclude -Isrc tests\render_wav.cpp src\ambience_mixer.cpp -o build\render_wav.exe
if errorlevel 1 exit /b 1
echo Done: audio\build\audio_lab.exe  audio\build\render_wav.exe
