$ErrorActionPreference = 'Stop'
# One-off edit for docs/gpu_voxels.md: wraps the body/turret part of UnitClass::Unit_Draw_Voxel
# in the GPU-first, CPU-again loop (re-indented by one tab). Run once.
$path = 'C:\Westwood\SUN\OpenTS-src\code\unit.cpp'
$text = [System.IO.File]::ReadAllText($path)
$nl = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }
$lines = [System.Collections.Generic.List[string]]::new($text -split "`r?`n")
if ($text.Contains('GpuVoxel_Open_Job')) { throw 'already wrapped' }
$start = -1
for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -eq "`tSurface * old_surface = LogicalSurface;") { $start = $i; break } }
$shape = -1
for ($i = $start; $i -lt $lines.Count; $i++) { if ($lines[$i] -like 'void UnitClass::Unit_Draw_Shape*') { $shape = $i; break } }
if ($start -lt 0 -or $shape -lt 0) { throw 'anchors not found' }
$close = -1
for ($i = $shape; $i -gt $start; $i--) { if ($lines[$i] -eq '}') { $close = $i; break } }
if ($close -lt 0) { throw 'closing brace not found' }
# Drop trailing blank lines of the body.
$bodyEnd = $close - 1
while ($bodyEnd -gt $start -and $lines[$bodyEnd].Trim() -eq '') { $bodyEnd-- }
$body = @()
for ($i = $start; $i -le $bodyEnd; $i++) { if ($lines[$i].Trim() -eq '') { $body += '' } else { $body += "`t" + $lines[$i] } }
$head = @(
"	/*",
"	 * GPU voxels (gpuvoxel.h, docs/gpu_voxels.md): on true-colour frames of the GPU world view an",
"	 * uncloaked, normally seen vehicle is first drawn as a GPU job (hull, turret and barrel are",
"	 * prepared, not rasterised; their image is made on the GPU). If anything in it cannot be",
"	 * done that way the job is dropped and the very same code runs again on the CPU, as before.",
"	 * The shadow above is drawn once, by the CPU path, either way. Render-only.",
"	 */",
"	bool const gpu_first = Gpu_Voxel_Eligible();",
"	for (int attempt = gpu_first ? 0 : 1; attempt < 2; attempt++) {",
"		int gpu_job = -1;",
"		if (attempt == 0) {",
"			Rect const compose_rect = EightBitSurface->Get_Rect();",
"			gpu_job = GpuVoxel_Open_Job(has_turret ? &compose_rect : nullptr);",
"			if (gpu_job < 0) {",
"				continue;",
"			}",
"		}",
"		drawpoint = xdrawpoint;",
"		cliprect = xcliprect;",
"		flags = SHAPE_NORMAL;",
""
)
$tail = @(
"",
"		if (gpu_job >= 0 && GpuVoxel_Close_Job(gpu_job)) {",
"			break;",
"		}",
"	}"
)
$new = [System.Collections.Generic.List[string]]::new()
for ($i = 0; $i -lt $start; $i++) { $new.Add($lines[$i]) }
$head | ForEach-Object { $new.Add($_) }
$body | ForEach-Object { $new.Add($_) }
$tail | ForEach-Object { $new.Add($_) }
for ($i = $bodyEnd + 1; $i -lt $lines.Count; $i++) { $new.Add($lines[$i]) }
[System.IO.File]::WriteAllText($path, ($new -join $nl))
Write-Output "wrapped lines $($start+1)..$($bodyEnd+1)"
