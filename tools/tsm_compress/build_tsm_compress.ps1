# Builds tsm_compress.exe into -Out (default: this folder's build subdirectory).
param(
	[string]$Out = (Join-Path $PSScriptRoot 'build'),
	[string]$BuildDir = ''
)
$ErrorActionPreference = 'Stop'

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent (Split-Path -Parent $ScriptDir)
$Src = Join-Path $ScriptDir 'tsm_compress.cpp'
if (-not $BuildDir) {
	$BuildDir = Join-Path $RepoRoot 'build-shaderc-x64'
}
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Exe = Join-Path $Out 'tsm_compress.exe'
$Obj = Join-Path $Out 'tsm_compress.obj'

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

$NvttDir = Join-Path $RepoRoot 'thirdparty\bgfx.cmake\bimg\3rdparty\nvtt'
$StbDir = Join-Path $RepoRoot 'thirdparty\bgfx.cmake\bimg\3rdparty\stb'
$BxInc = Join-Path $RepoRoot 'thirdparty\bgfx.cmake\bx\include'
$BxCompat = Join-Path $RepoRoot 'thirdparty\bgfx.cmake\bx\include\compat\msvc'
$BimgLib = Join-Path $BuildDir 'cmake\bimg\Release\bimg_encode.lib'
$BimgBaseLib = Join-Path $BuildDir 'cmake\bimg\Release\bimg.lib'
$BxLib = Join-Path $BuildDir 'cmake\bx\Release\bx.lib'

$Cmd = "`"$VsVars`" && cl.exe /nologo /std:c++20 /O2 /EHsc /MD /DNDEBUG /I`"$NvttDir`" /I`"$StbDir`" /I`"$BxInc`" /I`"$BxCompat`" /Fo`"$Obj`" /Fe`"$Exe`" `"$Src`" `"$BimgLib`" `"$BimgBaseLib`" `"$BxLib`""
cmd.exe /c $Cmd
if ($LASTEXITCODE -ne 0) {
	throw "tsm_compress build failed with exit code $LASTEXITCODE"
}
Write-Host "Built: $Exe ($((Get-Item $Exe).Length) bytes)"
