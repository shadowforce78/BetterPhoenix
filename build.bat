@echo off
rem Needs Python and Zig (pip install ziglang). Close Discord first: betterphoenix.dll is locked while it runs.
cd /d "%~dp0"
python tools\build.py %*
pause
