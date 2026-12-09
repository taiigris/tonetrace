# Installs Tonetrace.vst3 (next to this script) into the system VST3 folder (C:\Program Files\Common Files\VST3).
# Asks for administrator rights when needed. Run it through Install.cmd (double-click) or:
#   powershell -ExecutionPolicy Bypass -File install.ps1 [-Target <folder>]
param([string]$Target = (Join-Path $env:CommonProgramFiles 'VST3'))
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$source = Join-Path $here 'Tonetrace.vst3'
if (-not (Test-Path (Join-Path $source 'Contents\x86_64-win\Tonetrace.vst3'))) {
    Write-Host "Tonetrace.vst3 not found next to install.ps1 - unpack the whole ZIP first." -ForegroundColor Red
    exit 1
}

# The system VST3 folder needs administrator rights: start again elevated.
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$probe = Join-Path $Target ('.tonetrace-write-test-' + [guid]::NewGuid())
$canWrite = $false
try { New-Item -ItemType Directory -Force -Path $Target | Out-Null; New-Item -ItemType File -Path $probe | Out-Null; Remove-Item $probe; $canWrite = $true } catch {}
if (-not $canWrite -and -not $isAdmin) {
    Write-Host "Administrator rights are needed for $Target - Windows asks now."
    $p = Start-Process -FilePath 'powershell.exe' -Verb RunAs -Wait -PassThru -ArgumentList @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$($MyInvocation.MyCommand.Path)`"", '-Target', "`"$Target`"")
    exit $p.ExitCode
}

# A ZIP from the internet marks every file; the DAW would not care, but Windows' SmartScreen might.
Get-ChildItem -Path $source -Recurse -File | Unblock-File -ErrorAction SilentlyContinue

$dest = Join-Path $Target 'Tonetrace.vst3'
if (Test-Path $dest) {
    # attributes first, or the system / hidden bundle files refuse to go
    Get-ChildItem -Path $dest -Recurse -Force | ForEach-Object { $_.Attributes = 'Normal' }
    (Get-Item $dest -Force).Attributes = 'Directory'
    Remove-Item -Recurse -Force $dest
}
Copy-Item -Recurse -Force $source $dest
# Bundle icon in Explorer: desktop.ini and PlugIn.ico are system files and the folder is marked (as the VST3 SDK does it).
foreach ($f in 'desktop.ini', 'PlugIn.ico') {
    $file = Join-Path $dest $f
    if (Test-Path $file) { (Get-Item $file -Force).Attributes = 'Hidden, System' }
}
(Get-Item $dest -Force).Attributes = 'Directory, ReadOnly'
Write-Host "Installed to $dest" -ForegroundColor Green
Write-Host "Restart your DAW or rescan the plug-ins."
exit 0
