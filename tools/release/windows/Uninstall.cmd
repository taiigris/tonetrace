@echo off
rem Double-click: removes Tonetrace.vst3 again (models and MIDI files stay).
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0uninstall.ps1" %*
pause
