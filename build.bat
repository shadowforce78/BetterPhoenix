@echo off
rem Needs Python and Zig (pip install ziglang).
cd /d "%~dp0"
python tools\build.py %*
pause
