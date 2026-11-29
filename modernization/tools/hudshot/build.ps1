# Builds hudshot.exe (32-bit, like the game) outside the engine target, then draws the previews.
# Nothing here touches the engine build or the install.
param([string]$OutDir = '', [string]$Mode = '')
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here '..\..\paths.ps1')
$code = "$SunEngine\code"
if (-not $OutDir) { $OutDir = "$SunMod\docs\_triage\evidence\b41-observer-ui" }
New-Item -ItemType Directory -Force "$here\_gen", "$here\_out", $OutDir | Out-Null
& py -I "$here\extract.py"
foreach ($name in 'Fonts', 'Shell', 'Cameos') {
    if (-not (Test-Path "$here\_out\$name")) { cmd /c mklink /J "$here\_out\$name" "$SunGame\$name" | Out-Null }
}
$bat = "$here\_out\build.bat"
@"
@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "$here\_out"
cl /nologo /std:c++20 /Zc:__cplusplus /EHsc /MT /O1 /W1 /DWIN32 /D_WINDOWS /D_MBCS /DNOMINMAX /DNO_BLOWFISH_DLL /I "$here" /I $code /I $SunEngine\build\generated /I $SunMod\include "$here\hudshot.cpp" $code\shelldraw.cpp $SunMod\tools\shellshot\stubs.cpp /Fe:hudshot.exe /link gdiplus.lib user32.lib gdi32.lib ole32.lib winmm.lib
"@ | Set-Content -Encoding ASCII $bat
& cmd /c $bat
if ($LASTEXITCODE -eq 0) { Push-Location "$here\_out"; & "$here\_out\hudshot.exe" $OutDir $Mode; Pop-Location }
