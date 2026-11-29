$ErrorActionPreference = 'Continue'
# Compiles only the GPU voxel compute shaders into code/shaders/generated, with the flags
# build_shaders.ps1 uses (for when another shader of the tree does not compile at the moment).
. (Join-Path $PSScriptRoot '..\paths.ps1')
$Engine = $SunEngine
$Shaderc = Get-ChildItem -Path "$Engine\build-shaderc-x64" -Recurse -Filter 'shaderc*.exe' | Where-Object { $_.Directory.Name -eq 'Release' } | Select-Object -First 1 -ExpandProperty FullName
$Inc = "$Engine\thirdparty\bgfx.cmake\bgfx\src"
$Dir = "$Engine\code\shaders"
$Out = "$Dir\generated"
foreach ($n in @('cs_voxkey','cs_voxtexel','cs_voxfill','cs_voxclear')) {
	foreach ($p in @(@('s_5_0','windows','dxbc','dxbc'),@('s_6_0','windows','dxil','dxil'),@('spirv','linux','spirv','spv'))) {
		$dst = "$Out\$($p[2])\$n.sc.bin.h"
		$log = & $Shaderc -f "$Dir\$n.sc" -o $dst --bin2c "$($n)_$($p[3])" --type compute --platform $p[1] --profile $p[0] --varyingdef "$Dir\varying_gpupost.def.sc" -i $Inc -O 3 --Werror 2>&1
		Write-Output "$n $($p[0]) exit=$LASTEXITCODE"
		if ($LASTEXITCODE -ne 0) { $log | Select-Object -First 30 | ForEach-Object { Write-Output "  $_" } }
	}
}
