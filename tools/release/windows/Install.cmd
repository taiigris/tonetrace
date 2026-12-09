@echo off
rem Double-click: installs Tonetrace.vst3 into C:\Program Files\Common Files\VST3 (asks for administrator rights).
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
pause
