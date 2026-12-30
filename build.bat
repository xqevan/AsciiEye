@echo off
cd /d "%~dp0"
g++ -O3 -ffast-math -std=c++11 -static -mwindows main.cpp -o AsciiEye.exe -lgdi32 -luser32
if errorlevel 1 (echo Build failed. Check that MinGW g++ is installed. & pause & exit /b 1)
start "" AsciiEye.exe
