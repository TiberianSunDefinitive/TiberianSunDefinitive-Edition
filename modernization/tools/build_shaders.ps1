param([string]$EngineRoot = "")
$ErrorActionPreference = 'Stop'

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = (Resolve-Path (Join-Path $ScriptDir '..\..')).Path
if (Test-Path -LiteralPath (Join-Path $RepoRoot 'code\shaders')) {
	$MainRoot = $RepoRoot
} else {
	$MainRoot = Join-Path $RepoRoot 'OpenTS-src'
}
$ReuseShaderc = [bool]$EngineRoot
if (-not $EngineRoot) { $EngineRoot = $MainRoot }
$BgfxCmakeDir = Join-Path $MainRoot 'thirdparty\bgfx.cmake'
$BgfxSrcInclude = Join-Path $BgfxCmakeDir 'bgfx\src'
$ShadercBuildDir = Join-Path $MainRoot 'build-shaderc-x64'
$ShaderDir = Join-Path $EngineRoot 'code\shaders'
$OutDir = Join-Path $ShaderDir 'generated'

if (-not $ReuseShaderc) {
Write-Host "=== Configuring x64 shaderc build ==="
& cmake -S $BgfxCmakeDir -B $ShadercBuildDir -G "Visual Studio 17 2022" -A x64 `
	-DBGFX_BUILD_TOOLS=ON `
	-DBGFX_BUILD_TOOLS_SHADER=ON `
	-DBGFX_BUILD_EXAMPLES=OFF `
	-DBGFX_INSTALL=OFF `
	-DBGFX_CUSTOM_TARGETS=OFF
if ($LASTEXITCODE -ne 0) {
	throw "CMake configure for x64 shaderc failed with exit code $LASTEXITCODE"
}

Write-Host "=== Building x64 shaderc (Release) ==="
& cmake --build $ShadercBuildDir --config Release --target shaderc --parallel
if ($LASTEXITCODE -ne 0) {
	throw "CMake build for x64 shaderc failed with exit code $LASTEXITCODE"
}
}

$ShadercExe = Get-ChildItem -Path $ShadercBuildDir -Recurse -Filter 'shaderc*.exe' |
	Where-Object { $_.Directory.Name -eq 'Release' } |
	Select-Object -First 1 -ExpandProperty FullName

if (-not $ShadercExe) {
	$ShadercExe = Get-ChildItem -Path $ShadercBuildDir -Recurse -Filter 'shaderc*.exe' |
		Select-Object -First 1 -ExpandProperty FullName
}

if (-not $ShadercExe -or -not (Test-Path $ShadercExe)) {
	throw "Unable to locate compiled shaderc executable under $ShadercBuildDir"
}
$ShadercDir = Split-Path -Parent $ShadercExe
Write-Host "Using shaderc: $ShadercExe"

$SdkBinRoot = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
if (-not (Test-Path $SdkBinRoot)) {
	throw "Windows 10 SDK bin directory not found at $SdkBinRoot"
}

$SdkX64Dir = Get-ChildItem -Path $SdkBinRoot -Directory |
	Sort-Object Name -Descending |
	ForEach-Object { Join-Path $_.FullName 'x64' } |
	Where-Object { (Test-Path (Join-Path $_ 'dxcompiler.dll')) -and (Test-Path (Join-Path $_ 'dxil.dll')) } |
	Select-Object -First 1

if (-not $SdkX64Dir) {
	throw "Unable to locate Windows SDK x64 dxcompiler.dll and dxil.dll under $SdkBinRoot"
}

if (-not $ReuseShaderc) { Copy-Item -Path (Join-Path $SdkX64Dir 'dxcompiler.dll') -Destination $ShadercDir -Force }
if (-not $ReuseShaderc) { Copy-Item -Path (Join-Path $SdkX64Dir 'dxil.dll') -Destination $ShadercDir -Force }
Write-Host "Copied dxcompiler.dll and dxil.dll from $SdkX64Dir"

$Profiles = @(
	@{ Profile = 's_5_0'; Platform = 'windows'; Folder = 'dxbc';  Suffix = 'dxbc' },
	@{ Profile = 's_6_0'; Platform = 'windows'; Folder = 'dxil';  Suffix = 'dxil' },
	@{ Profile = 'spirv'; Platform = 'linux';   Folder = 'spirv'; Suffix = 'spv'  }
)

$Shaders = @(
	@{ Name = 'vs_gputerrain';   Type = 'vertex';   Varying = 'varying_gputerrain.def.sc' },
	@{ Name = 'vs_gputerrain_mesh'; Type = 'vertex'; Varying = 'varying_gputerrain_mesh.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain';   Type = 'fragment'; Varying = 'varying_gputerrain.def.sc' },
	@{ Name = 'fs_gputerrain_land'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain_snow'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain_snow_land'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain_sheets'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain_sheets_land'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain_sheets_snow'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'fs_gputerrain_sheets_snow_land'; Type = 'fragment'; Varying = 'varying_gputerrain.def.sc'; Optional = $true },
	@{ Name = 'vs_gpulight';     Type = 'vertex';   Varying = 'varying_gpulight.def.sc' },
	@{ Name = 'fs_gpulight';     Type = 'fragment'; Varying = 'varying_gpulight.def.sc' },
	@{ Name = 'vs_gpusprite';    Type = 'vertex';   Varying = 'varying_gpusprite.def.sc' },
	@{ Name = 'fs_gpusprite';    Type = 'fragment'; Varying = 'varying_gpusprite.def.sc' },
	@{ Name = 'fs_unitoutline';  Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'vs_glow';         Type = 'vertex';   Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_glow';         Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'vs_haze';         Type = 'vertex';   Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_haze_splat';   Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_haze_resolve'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_weather';      Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_weather_bank'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_overlaykey';   Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_uirestore';    Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_mapmask';      Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'vs_worldfx';      Type = 'vertex';   Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_worldfx';      Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_worldfx_map';  Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_worldfx_scene'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_worldfx_mutant'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_worldfx_mutant_field'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_worldlight';   Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_worldlight_noface'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_worldlight_soft'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_waterfx';      Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_waterfx_basic'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_waterfx_rock'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_waterfx_mist'; Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_hdrbloom';     Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'fs_hdrresolve';   Type = 'fragment'; Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'vs_shroud';       Type = 'vertex';   Varying = 'varying_shroud.def.sc' },
	@{ Name = 'fs_shroud';       Type = 'fragment'; Varying = 'varying_shroud.def.sc' },
	@{ Name = 'fs_present_sharp'; Type = 'fragment'; Varying = 'varying_shroud.def.sc' },
	@{ Name = 'fs_wscale';       Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_ws_xbr';       Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_ws_xbrz';      Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_ws_hqx';       Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_present_hdr10'; Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_clip_nv12';    Type = 'fragment'; Varying = 'varying_shroud.def.sc' },
	@{ Name = 'fs_aa_fxaa';       Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_aa_smaa_edge';  Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_aa_smaa_blend'; Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_zoommask';     Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'fs_zoomdetail';   Type = 'fragment'; Varying = 'varying_shroud.def.sc'; Optional = $true },
	@{ Name = 'vs_cfx';          Type = 'vertex';   Varying = 'varying_cfx.def.sc' },
	@{ Name = 'fs_cfx';          Type = 'fragment'; Varying = 'varying_cfx.def.sc' },
	@{ Name = 'fs_vqa_decode';   Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_vqa_restore';  Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_vqa_present';  Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'cs_span_input';   Type = 'compute';  Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'cs_span_conv3x3'; Type = 'compute';  Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'cs_span_cat1x1';  Type = 'compute';  Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'cs_span_shuffle'; Type = 'compute';  Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_holoshell';    Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_shell_layer';  Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_shell_glass';  Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'cs_voxkey';       Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxtexel';     Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxfill';      Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxclear';     Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxhikey';     Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxhitexel';   Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxhifill';    Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'cs_voxhiclear';   Type = 'compute';  Varying = 'varying_gpupost.def.sc' },
	@{ Name = 'vs_grassblade';   Type = 'vertex';   Varying = 'varying_grassblade.def.sc'; Optional = $true },
	@{ Name = 'fs_grassblade';   Type = 'fragment'; Varying = 'varying_grassblade.def.sc'; Optional = $true },
	@{ Name = 'fs_wdstep';      Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_wdpush';      Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_wdresolve';   Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'fs_wdsplat';     Type = 'fragment'; Varying = 'varying_gpupost.def.sc'; Optional = $true },
	@{ Name = 'vs_gpumesh';     Type = 'vertex';   Varying = 'varying_gpumesh.def.sc'; Optional = $true },
	@{ Name = 'fs_gpumesh';     Type = 'fragment'; Varying = 'varying_gpumesh.def.sc'; Optional = $true },
	@{ Name = 'fs_gpumesh_zoom'; Type = 'fragment'; Varying = 'varying_gpumesh.def.sc'; Optional = $true },
	@{ Name = 'vs_tibmodels';   Type = 'vertex';   Varying = 'varying_tibmodels.def.sc'; Optional = $true },
	@{ Name = 'fs_tibmodels';   Type = 'fragment'; Varying = 'varying_tibmodels.def.sc'; Optional = $true },
	@{ Name = 'fs_tibmodels_zoom'; Type = 'fragment'; Varying = 'varying_tibmodels.def.sc'; Optional = $true },
	@{ Name = 'fs_gpumesh_tile'; Type = 'fragment'; Varying = 'varying_gpumesh_tile.def.sc' },
	@{ Name = 'vs_gpumesh_shadow'; Type = 'vertex'; Varying = 'varying_gpumesh_shadow.def.sc'; Optional = $true },
	@{ Name = 'fs_gpumesh_shadow'; Type = 'fragment'; Varying = 'varying_gpumesh_shadow.def.sc'; Optional = $true },
	@{ Name = 'vs_gpumuzzle';   Type = 'vertex';   Varying = 'varying_gpumuzzle.def.sc'; Optional = $true },
	@{ Name = 'fs_gpumuzzle';   Type = 'fragment'; Varying = 'varying_gpumuzzle.def.sc'; Optional = $true }
)

foreach ($p in $Profiles) {
	$ProfileDir = Join-Path $OutDir $p.Folder
	New-Item -ItemType Directory -Path $ProfileDir -Force | Out-Null
}

Write-Host "=== Compiling shaders ==="
$CompiledCount = 0
foreach ($s in $Shaders) {
	$SrcPath = Join-Path $ShaderDir "$($s.Name).sc"
	$VaryingPath = Join-Path $ShaderDir $s.Varying
	if (-not (Test-Path $SrcPath)) {
		if ($s.Optional) {
			# Source lives on a branch that has not merged yet: skip it there.
			Write-Host "Skipping $($s.Name): source not in this tree"
			continue
		}
		throw "Missing shader source: $SrcPath"
	}
	if (-not (Test-Path $VaryingPath)) {
		throw "Missing varying definition: $VaryingPath"
	}

	foreach ($p in $Profiles) {
		$DstPath = Join-Path $OutDir "$($p.Folder)\$($s.Name).sc.bin.h"
		$SymbolName = "$($s.Name)_$($p.Suffix)"

		& $ShadercExe `
			-f $SrcPath `
			-o $DstPath `
			--bin2c $SymbolName `
			--type $s.Type `
			--platform $p.Platform `
			--profile $p.Profile `
			--varyingdef $VaryingPath `
			-i $BgfxSrcInclude `
			-O 3 `
			--Werror

		if ($LASTEXITCODE -ne 0) {
			throw "shaderc failed on $($s.Name) ($($p.Profile)) with exit code $LASTEXITCODE"
		}
		if (-not (Test-Path $DstPath) -or (Get-Item $DstPath).Length -le 0) {
			throw "shaderc produced empty or missing output: $DstPath"
		}
		$CompiledCount++
		Write-Host "OK: $($p.Folder)/$($s.Name).sc.bin.h ($SymbolName)"
	}
}

Write-Host "=== Compiled $CompiledCount shader outputs successfully ==="
