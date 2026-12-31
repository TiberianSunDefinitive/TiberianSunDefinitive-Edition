# Builds ground_compress.exe into the folder -Out (default: this one's build).
param([string]$Out = (Join-Path $PSScriptRoot 'build'))
$ErrorActionPreference = 'Stop'
$where = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$root = & $where -products * -latest -version '[17,18)' -property installationPath
$vars = Join-Path $root 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vars)) { throw 'Cannot find vcvars64.bat' }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$src = Join-Path $PSScriptRoot 'ground_compress.cpp'
cmd.exe /c "`"$vars`" >nul 2>nul && cl.exe /nologo /std:c++20 /O2 /arch:AVX2 /EHsc /MT /W3 /DNDEBUG /DNOMINMAX /Fo`"$Out\ground_compress.obj`" /Fe`"$Out\ground_compress.exe`" `"$src`""
if ($LASTEXITCODE -ne 0) { throw "ground_compress build failed with exit code $LASTEXITCODE" }
