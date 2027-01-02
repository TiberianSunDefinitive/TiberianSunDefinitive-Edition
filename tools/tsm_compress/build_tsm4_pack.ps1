# Builds tsm4_pack.exe into -Out (default: this folder's build subdirectory).
param(
	[string]$Out = (Join-Path $PSScriptRoot 'build'),
	[string]$BuildDir = ''
)
$ErrorActionPreference = 'Stop'

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$CodeDir = Join-Path $RepoRoot 'code'
$ZstdDir = Join-Path $RepoRoot 'thirdparty\zstd'
$Src = Join-Path $ScriptDir 'tsm4_pack.cpp'
$TsmFileCpp = Join-Path $CodeDir 'tsmfile.cpp'
$ZstdFileCpp = Join-Path $CodeDir 'zstdfile.cpp'

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Exe = Join-Path $Out 'tsm4_pack.exe'

$VsVars = $null
$VsWhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $VsWhere) {
	$VsRoot = & $VsWhere -products * -latest -version '[17,18)' -property installationPath
	if ($VsRoot) {
		$Candidate = Join-Path $VsRoot 'VC\Auxiliary\Build\vcvars64.bat'
		if (Test-Path $Candidate) { $VsVars = $Candidate }
	}
}
if (-not $VsVars) {
	foreach ($Candidate in @(
		'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat',
		'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
	)) {
		if (Test-Path $Candidate) { $VsVars = $Candidate; break }
	}
}
if (-not $VsVars) {
	throw "Cannot find vcvars64.bat"
}

$ZstdLib = $null
if ($BuildDir) {
	foreach ($Cand in @(
		(Join-Path $BuildDir 'thirdparty\Release\zstd.lib'),
		(Join-Path $BuildDir 'thirdparty\zstd.lib')
	)) {
		if (Test-Path $Cand) { $ZstdLib = $Cand; break }
	}
}

$ObjDir = Join-Path $Out 'obj_tsm4'
New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null

if ($ZstdLib) {
	$Cmd = "`"$VsVars`" && cl.exe /nologo /std:c++20 /O2 /EHsc /MT /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /I`"$CodeDir`" /I`"$ZstdDir`" /Fo`"$ObjDir\\`" /Fe`"$Exe`" `"$Src`" `"$TsmFileCpp`" `"$ZstdFileCpp`" `"$ZstdLib`""
} else {
	$ZstdSources = @(
		(Get-ChildItem -Path (Join-Path $ZstdDir 'common') -Filter '*.c').FullName
		(Get-ChildItem -Path (Join-Path $ZstdDir 'decompress') -Filter '*.c').FullName
		(Get-ChildItem -Path (Join-Path $ZstdDir 'compress') -Filter '*.c').FullName
	)
	$ZstdArgs = ($ZstdSources | ForEach-Object { "`"$_`"" }) -join ' '
	$Cmd = "`"$VsVars`" && cl.exe /nologo /std:c++20 /O2 /EHsc /MT /DNDEBUG /DZSTD_DISABLE_ASM=1 /D_CRT_SECURE_NO_WARNINGS /wd4100 /wd4127 /wd4244 /wd4267 /wd4324 /wd4334 /I`"$CodeDir`" /I`"$ZstdDir`" /I`"$ZstdDir\common`" /I`"$ZstdDir\decompress`" /I`"$ZstdDir\compress`" /Fo`"$ObjDir\\`" /Fe`"$Exe`" `"$Src`" `"$TsmFileCpp`" `"$ZstdFileCpp`" $ZstdArgs"
}
cmd.exe /c $Cmd
if ($LASTEXITCODE -ne 0) {
	throw "tsm4_pack build failed with exit code $LASTEXITCODE"
}
Write-Host "Built: $Exe ($((Get-Item $Exe).Length) bytes)"
