<#
  Compares two run_bench.ps1 result files.
  Reports the first frame whose FCRC interface-layer hash differs (or IDENTICAL over N frames), the simulation
  fingerprint (sim= and game=) and the % change
  of the median BENCH fields and avg fps from A (baseline) to B (candidate).

  Example:
    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\compare_bench.ps1 results\runA.txt results\runB.txt
#>
param(
    [Parameter(Mandatory = $true, Position = 0)][string]$A,
    [Parameter(Mandatory = $true, Position = 1)][string]$B
)
$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
foreach ($name in 'A', 'B') {
    $arg = Get-Variable -Name $name -ValueOnly
    # Accept a path, a path relative to the bench folder, or a bare label from results\.
    $candidates = @($arg, (Join-Path $BenchDir $arg), (Join-Path $BenchDir "results\$arg"), (Join-Path $BenchDir "results\$arg.txt"))
    $hit = $candidates | Where-Object { Test-Path $_ -PathType Leaf } | Select-Object -First 1
    if (-not $hit) { throw "Result file not found: $arg" }
    Set-Variable -Name $name -Value (Resolve-Path $hit).Path
}

function Read-Result([string]$path) {
    $lines = Get-Content $path
    $fcrc = @{}
    $sim = @{}
    $game = @{}
    $fgame = @{}
    foreach ($l in $lines) {
        if ($l -match 'SIMCRC frame=(\d+) game=([0-9a-f]+)') { $game[[int]$Matches[1]] = $Matches[2] }
        if ($l -match 'FCRC frame=(\d+) crc=([0-9a-f]+)') {
            $fcrc[[int]$Matches[1]] = $Matches[2]
            if ($l -match 'sim=([0-9a-f]+)') { $sim[[int]($l -replace '.*FCRC frame=(\d+).*', '$1')] = $Matches[1] }
            if ($l -match ' game=([0-9a-f]+)') { $fgame[[int]($l -replace '.*FCRC frame=(\d+).*', '$1')] = $Matches[1] }
        }
    }
    $bench = @($lines | Where-Object { $_ -match 'BENCH gscreen=' })
    $med = [ordered]@{}
    $intFields = 'gscreen', 'tactical', 'objects', 'blit', 'shroud', 'findpath', 'ai', 'upload', 'submit', 'cupload_kb'
    foreach ($k in $intFields) {
        $v = @(foreach ($b in $bench) { if ($b -match "\b$k=(\d+)") { [double]$Matches[1] } } ) | Sort-Object
        $n = @($v).Count
        $med[$k] = if ($n -eq 0) { [double]::NaN } elseif ($n % 2) { $v[[int][math]::Floor($n / 2)] } else { ($v[$n / 2 - 1] + $v[$n / 2]) / 2 }
    }
    foreach ($k in 'framems', 'p99ms', 'gpu', 'relightms') {
        $v = @(foreach ($b in $bench) { if ($b -match "\b$k=([\d.]+)") { [double]$Matches[1] } } ) | Sort-Object
        $n = @($v).Count
        $med[$k] = if ($n -eq 0) { [double]::NaN } elseif ($n % 2) { $v[[int][math]::Floor($n / 2)] } else { ($v[$n / 2 - 1] + $v[$n / 2]) / 2 }
    }
    $vmem = @(foreach ($b in $bench) { if ($b -match '\bvmem=(\d+)MB') { [double]$Matches[1] } })
    $med['max_vmem_mb'] = if ($vmem.Count -gt 0) { ($vmem | Measure-Object -Maximum).Maximum } else { [double]::NaN }
    $cfull = @(foreach ($b in $bench) { if ($b -match '\bcfull=(\d+)') { [double]$Matches[1] } })
    $med['total_cfull'] = if ($cfull.Count -gt 0) { ($cfull | Measure-Object -Sum).Sum } else { [double]::NaN }
    $done = $lines | Where-Object { $_ -match 'BENCH_DONE' } | Select-Object -Last 1
    $med['avgfps'] = if ($done -match 'avgfps=([\d.]+)') { [double]$Matches[1] } else { [double]::NaN }
    # A skirmish bench has no lockstep queue and so no SIMCRC lines; the drawn frames' FCRC game= stands in.
    $gameSource = 'SIMCRC'
    if ($game.Count -eq 0) { $game = $fgame; $gameSource = 'FCRC' }
    [pscustomobject]@{ Fcrc = $fcrc; Sim = $sim; Game = $game; GameSource = $gameSource; Median = $med }
}

$ra = Read-Result $A
$rb = Read-Result $B

Write-Host "A: $A"
Write-Host "B: $B"

$framesA = @($ra.Fcrc.Keys | Sort-Object)
$common = @($framesA | Where-Object { $rb.Fcrc.ContainsKey($_) })
if ($common.Count -eq 0) {
    Write-Host 'FCRC: no common frames to compare (was FrameChecksum off?)'
} else {
    $first = $null
    $diffs = 0
    foreach ($f in $common) {
        if ($ra.Fcrc[$f] -ne $rb.Fcrc[$f]) {
            $diffs++
            if ($null -eq $first) { $first = $f }
        }
    }
    if ($null -eq $first) {
        Write-Host "FCRC: IDENTICAL over $($common.Count) frames"
    } else {
        Write-Host "FCRC: FIRST DIFF at frame $first (A=$($ra.Fcrc[$first]) B=$($rb.Fcrc[$first])); $diffs of $($common.Count) frames differ"
    }
    $simFirst = $common | Where-Object { $ra.Sim.ContainsKey($_) -and $rb.Sim.ContainsKey($_) -and $ra.Sim[$_] -ne $rb.Sim[$_] } | Select-Object -First 1
    if ($ra.Sim.Count -gt 0 -and $rb.Sim.Count -gt 0) {
        if ($null -eq $simFirst) { Write-Host 'SIM : identical game state fingerprint on all common frames' }
        else { Write-Host "SIM : game state diverges at frame $simFirst (image differences from then on are not render changes)" }
    }
    if ($ra.Fcrc.Count -ne $rb.Fcrc.Count) {
        Write-Host "FCRC: frame counts differ (A=$($ra.Fcrc.Count) B=$($rb.Fcrc.Count))"
    }
}

$gameCommon = @($ra.Game.Keys | Where-Object { $rb.Game.ContainsKey($_) } | Sort-Object)
if ($gameCommon.Count -gt 0) {
    $gameFirst = $gameCommon | Where-Object { $ra.Game[$_] -ne $rb.Game[$_] } | Select-Object -First 1
    if ($null -eq $gameFirst) { Write-Host "GAME: $($ra.GameSource) game= identical over $($gameCommon.Count) frames" }
    else { Write-Host "GAME: $($ra.GameSource) game= first differs at frame $gameFirst" }
}
Write-Host 'IMAGE: compare the GPU frame images with tools\gpubench\compare_shots.py (FCRC crc= covers the interface layer only).'

$rows = foreach ($k in $ra.Median.Keys) {
    $va = $ra.Median[$k]; $vb = $rb.Median[$k]
    $pct = if ($va -and -not [double]::IsNaN($va) -and -not [double]::IsNaN($vb)) { '{0:+0.0;-0.0;0.0}%' -f (100.0 * ($vb - $va) / $va) } else { 'n/a' }
    [pscustomobject]@{ Field = $k; A = $va; B = $vb; Change = $pct }
}
$rows | Format-Table -AutoSize | Out-String -Width 200 | Write-Host
Write-Host '(BENCH fields are time per call, lower is better; avgfps higher is better.)'
