# Builds shellshot.exe (32-bit, like the game) outside the engine target. Nothing here touches
# the engine build or the install: the exe, its generated sources and its linked Fonts and Shell
# folders all live under tools\shellshot.
param([string]$Source = '', [string]$Exe = 'shellshot.exe', [string]$Defines = '')
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here '..\..\paths.ps1')
$code = "$SunEngine\code"
if ($Source -eq '') { $Source = "$code\shellachieve.cpp" }
New-Item -ItemType Directory -Force "$here\_gen", "$here\_out" | Out-Null
& py -I "$here\extract.py"
Copy-Item $Source "$here\_gen\shellachieve_copy.cpp" -Force
Copy-Item "$here\shim\profile.h" "$here\_gen\profile.h" -Force
foreach ($name in 'Fonts', 'Shell') {
    if (-not (Test-Path "$here\_out\$name")) { cmd /c mklink /J "$here\_out\$name" "$SunGame\$name" | Out-Null }
}
$bat = "$here\_out\build.bat"
@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "$here\_out"
cl /nologo /std:c++20 /Zc:__cplusplus /EHsc /MT /O1 /W1 /DWIN32 /D_WINDOWS /D_MBCS /DNOMINMAX $Defines /DNO_BLOWFISH_DLL /I "$here\_gen" /I "$here" /I $code /I $SunEngine\build\generated /I $SunMod\include "$here\shellshot.cpp" $code\shelldraw.cpp "$here\stubs.cpp" /Fe:$Exe /link gdiplus.lib user32.lib gdi32.lib ole32.lib winmm.lib
"@ | Set-Content -Encoding ASCII $bat
& cmd /c $bat
