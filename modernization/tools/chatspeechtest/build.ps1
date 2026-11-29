# Builds harness.exe (32-bit, like the game) from the real code\chatspeech.cpp. Piper\ is looked up
# beside the exe, so _out\Piper is a junction to the install's Piper folder.
param([string]$Exe = 'harness.exe')
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here '..\..\paths.ps1')
$code = "$SunEngine\code"
New-Item -ItemType Directory -Force "$here\_out" | Out-Null
if (-not (Test-Path "$here\_out\Piper")) { cmd /c mklink /J "$here\_out\Piper" "$SunGame\Piper" | Out-Null }
$bat = "$here\_out\build.bat"
@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "$here\_out"
cl /nologo /std:c++20 /Zc:__cplusplus /EHsc /MT /O1 /W1 /DWIN32 /D_WINDOWS /D_MBCS /DNOMINMAX /I $code /I $SunEngine\build\generated /I $SunMod\include "$here\harness.cpp" $code\chatspeech.cpp /Fe:$Exe /link user32.lib ole32.lib winmm.lib sapi.lib
"@ | Set-Content -Encoding ASCII $bat
& cmd /c $bat
