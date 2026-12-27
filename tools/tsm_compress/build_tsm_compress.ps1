$ErrorActionPreference = 'Stop'

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$Src = Join-Path $ScriptDir 'tsm_compress.cpp'
$OutDir = 'F:\SUN-DEV\work\_scratch\bldg3d-gpu\wip'
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$Exe = Join-Path $OutDir 'tsm_compress.exe'
$Obj = Join-Path $OutDir 'tsm_compress.obj'

$VsVars = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $VsVars)) {
	$VsVars = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
}
if (-not (Test-Path $VsVars)) {
	throw "Cannot find vcvars64.bat"
}

$NvttDir = 'F:\SUN-DEV\OpenTS-src\thirdparty\bgfx.cmake\bimg\3rdparty\nvtt'
$StbDir = 'F:\SUN-DEV\OpenTS-src\thirdparty\bgfx.cmake\bimg\3rdparty\stb'
$BxInc = 'F:\SUN-DEV\OpenTS-src\thirdparty\bgfx.cmake\bx\include'
$BxCompat = 'F:\SUN-DEV\OpenTS-src\thirdparty\bgfx.cmake\bx\include\compat\msvc'
$BimgLib = 'F:\SUN-DEV\OpenTS-src\build-shaderc-x64\cmake\bimg\Release\bimg_encode.lib'
$BimgBaseLib = 'F:\SUN-DEV\OpenTS-src\build-shaderc-x64\cmake\bimg\Release\bimg.lib'
$BxLib = 'F:\SUN-DEV\OpenTS-src\build-shaderc-x64\cmake\bx\Release\bx.lib'

$Cmd = "`"$VsVars`" && cl.exe /nologo /std:c++20 /O2 /EHsc /MD /DNDEBUG /I`"$NvttDir`" /I`"$StbDir`" /I`"$BxInc`" /I`"$BxCompat`" /Fo`"$Obj`" /Fe`"$Exe`" `"$Src`" `"$BimgLib`" `"$BimgBaseLib`" `"$BxLib`""
cmd.exe /c $Cmd
if ($LASTEXITCODE -ne 0) {
	throw "tsm_compress build failed with exit code $LASTEXITCODE"
}
Write-Host "Built: $Exe ($((Get-Item $Exe).Length) bytes)"
