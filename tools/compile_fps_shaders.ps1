param(
	[string]$EngineRoot = "",
	[string]$MainRoot = $env:OPENTS_MAIN_ROOT
)
$ErrorActionPreference = 'Stop'

if (-not $EngineRoot) {
	$EngineRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
}

if (-not $MainRoot) {
	$MainRoot = $EngineRoot
}
$ShadercExe = Join-Path $MainRoot 'build-shaderc-x64\cmake\bgfx\Release\shaderc.exe'
$BgfxSrcInclude = Join-Path $MainRoot 'thirdparty\bgfx.cmake\bgfx\src'
$ShaderDir = Join-Path $EngineRoot 'code\shaders'
$OutDir = Join-Path $ShaderDir 'generated'

if (-not (Test-Path $ShadercExe)) {
	throw "shaderc.exe not found at $ShadercExe (pass -MainRoot or set OPENTS_MAIN_ROOT)"
}

$Profiles = @(
	@{ Profile = 's_5_0'; Platform = 'windows'; Folder = 'dxbc';  Suffix = 'dxbc' },
	@{ Profile = 's_6_0'; Platform = 'windows'; Folder = 'dxil';  Suffix = 'dxil' },
	@{ Profile = 'spirv'; Platform = 'linux';   Folder = 'spirv'; Suffix = 'spv'  }
)

$Shaders = @(
	@{ Name = 'vs_fps_sky';       Type = 'vertex';   Varying = 'varying_fps_sky.def.sc' },
	@{ Name = 'fs_fps_sky';       Type = 'fragment'; Varying = 'varying_fps_sky.def.sc' },
	@{ Name = 'vs_fps_terrain';   Type = 'vertex';   Varying = 'varying_fps_terrain.def.sc' },
	@{ Name = 'fs_fps_terrain';   Type = 'fragment'; Varying = 'varying_fps_terrain.def.sc' },
	@{ Name = 'vs_fps_mesh';      Type = 'vertex';   Varying = 'varying_gpumesh.def.sc' },
	@{ Name = 'fs_fps_mesh';      Type = 'fragment'; Varying = 'varying_gpumesh.def.sc' },
	@{ Name = 'vs_fps_tib';       Type = 'vertex';   Varying = 'varying_tibmodels.def.sc' },
	@{ Name = 'fs_fps_tib';       Type = 'fragment'; Varying = 'varying_tibmodels.def.sc' },
	@{ Name = 'vs_fps_billboard'; Type = 'vertex';   Varying = 'varying_fps_billboard.def.sc' },
	@{ Name = 'fs_fps_billboard'; Type = 'fragment'; Varying = 'varying_fps_billboard.def.sc' }
)

foreach ($p in $Profiles) {
	New-Item -ItemType Directory -Path (Join-Path $OutDir $p.Folder) -Force | Out-Null
}

$count = 0
foreach ($s in $Shaders) {
	$src = Join-Path $ShaderDir "$($s.Name).sc"
	$var = Join-Path $ShaderDir $s.Varying
	foreach ($p in $Profiles) {
		$dst = Join-Path $OutDir "$($p.Folder)\$($s.Name).sc.bin.h"
		$sym = "$($s.Name)_$($p.Suffix)"
		& $ShadercExe `
			-f $src `
			-o $dst `
			--bin2c $sym `
			--type $s.Type `
			--platform $p.Platform `
			--profile $p.Profile `
			--varyingdef $var `
			-i $BgfxSrcInclude `
			-i $ShaderDir `
			-O 3 `
			--Werror
		if ($LASTEXITCODE -ne 0) {
			throw "shaderc failed on $($s.Name) ($($p.Profile))"
		}
		$count++
		Write-Host "OK: $($p.Folder)/$($s.Name).sc.bin.h ($sym)"
	}
}
Write-Host "Compiled $count FPS shader binaries cleanly."
