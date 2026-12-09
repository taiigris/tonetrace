# Removes Tonetrace from this PC.
#   uninstall.ps1         removes Tonetrace.vst3 from the system VST3 folder
#   uninstall.ps1 -Logs   also removes the log folder (%LOCALAPPDATA%\Tonetrace\Logs)
# Kept: the transcription models (%LOCALAPPDATA%\Tonetrace\models, delete the folder by hand to free the space) and your
# MIDI files (Music\Tonetrace).
param([switch]$Logs, [string]$Target = (Join-Path $env:CommonProgramFiles 'VST3'))
$ErrorActionPreference = 'Stop'
$dest = Join-Path $Target 'Tonetrace.vst3'
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if ((Test-Path $dest) -and -not $isAdmin) {
    Write-Host "Administrator rights are needed to remove $dest - Windows asks now."
    $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$($MyInvocation.MyCommand.Path)`"", '-Target', "`"$Target`"")
    if ($Logs) { $argList += '-Logs' }
    $p = Start-Process -FilePath 'powershell.exe' -Verb RunAs -Wait -PassThru -ArgumentList $argList
    exit $p.ExitCode
}
if (Test-Path $dest) {
    Get-ChildItem -Path $dest -Recurse -Force | ForEach-Object { $_.Attributes = 'Normal' }
    (Get-Item $dest -Force).Attributes = 'Directory'
    Remove-Item -Recurse -Force $dest
    Write-Host "Removed $dest"
} else {
    Write-Host "Not installed: $dest"
}
if ($Logs) {
    $logDir = Join-Path $env:LOCALAPPDATA 'Tonetrace\Logs'
    if (Test-Path $logDir) { Remove-Item -Recurse -Force $logDir; Write-Host "Removed $logDir" } else { Write-Host "No log folder: $logDir" }
}
Write-Host "Restart your DAW or rescan the plug-ins. Models ($env:LOCALAPPDATA\Tonetrace\models) and your MIDI files were left alone."
exit 0
