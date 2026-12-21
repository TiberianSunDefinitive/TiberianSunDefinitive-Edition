<#
  Unified visual, campaign stability, and stress test suite for OpenTS.
  Runs all domain stress scenarios inside run_isolated.ps1 (never touching the install folder or owner desktop):
    1. devbench    : In-engine 35-contract & 13-net-sim matrix (6 lockstep + 7 hybrid rollback profiles)
    2. shell       : V2 shell UI & Developer report modal screenshots (-SHELLSHOT)
    3. lighting    : Night GALITE + GASPOT + Crate Appear/Capture/Disappear shader FX + Dawn Ground Mist + live Player HUD
    4. lightstress : Extreme Night GPU Light Arena (168 multi-tint GALITE posts + 24 sweeping GASPOT shadow cones + 40 night vehicles)
    5. structures  : 210+ multi-faction structure & base-defense fortress (slanted bars, damage ghosts, Firestorm, turrets, C4 collapses)
    6. weather     : Heavy Rain Thunderstorm (HarmlessStrike), Ion Storm (IonStrike), Firestorm Mutated Red-Zone grade + Gaussian clouds
    7. density     : ~3,024-unit 4-army combined-arms warzone (Phase 1 convoy convergence -> Phase 2 all-out artillery/sonic/flame/missile combat)
    8. campaign         : All 4 campaigns (GDI1A, NOD1A, FSGDI01, FSNOD01) with live mid-mission Save_Game -> Load_Game round-trip verification
    9. combined_arms    : Scrolling + FogOfWar + Water/Bridges/Tunnels/Air/Subterranean/Stealth/Superweapons/EMP on arivruns.map
   10. biomes_filters   : Snow Blizzard, Desert Dust + fast Day/Night glide relights, and Zoom Scaler filters (Lanczos2, xBRZ + VisualModeToggle, HQ4x)
   11. renderers        : Multi-backend GPU parity & timing sweep across D3D11 (1), D3D12 (2), and Vulkan (3)
   12. combat_saveload  : Heavy mid-battle Save/Load round-trip with active MassBattle, CombinedArms, aircraft, projectiles, and Firestorm
   13. rollback_density : Live 2P+2AI networked MassBattle stress soak with HeapFill (HybridRollback when supported by exe, else Lockstep)
   14. soak_4p_heapfill : Live 4P+2AI networked soak with 4 distinct HeapFill patterns, 10% loss/jitter/reorder, MassBattle, and mid-battle player drop
#>
param(
    [string]$Exe = '',
    [string]$ScratchRoot = '',
    [string]$Label = 'stress_suite',
    [string]$OutDir = '',
    [string]$SoakScript = '',
    [string]$DataDir = '',
    [string[]]$Suites = @('devbench', 'shell', 'lighting', 'lightstress', 'structures', 'weather', 'density', 'campaign', 'combined_arms', 'biomes_filters', 'renderers', 'combat_saveload', 'rollback_density', 'soak_4p_heapfill'),
    [int[]]$Renderers = @(1, 2, 3),
    [double]$MinAvgFps = 0,          # optional regression gate: fail a bench step if avgfps < MinAvgFps (0 = disabled)
    [double]$MaxP99Ms = 0,           # optional regression gate: fail a bench step if max_p99ms > MaxP99Ms (0 = disabled)
    [double]$MaxVmemMb = 0,          # optional regression gate: fail a bench step if max_vmem_mb > MaxVmemMb (0 = disabled)
    [string]$ReferenceDir = '',      # optional golden shot root (<ReferenceDir>\<step_suffix>_shots) for compare_shots.py
    [double]$ShotMaxPixels = 0.5,    # max differing % of pixels when -ReferenceDir is provided
    [int]$ShotTolerance = 2,         # per-channel tolerance when -ReferenceDir is provided
    [int]$TimeoutSec = 360
)
$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $BenchDir '..\paths.ps1')
if (-not $Exe) {
    $runOutExe = Join-Path $SunEngine 'RunOut\Game.exe'
    $Exe = if (Test-Path -LiteralPath $runOutExe) { $runOutExe } else { Join-Path $SunEngine 'build-x64\bin\Release\Game.exe' }
}
if (-not $ScratchRoot) { $ScratchRoot = Join-Path $SunWork '_scratch\stress_iso' }
$Runner = Join-Path $BenchDir 'run_isolated.ps1'
if (-not (Test-Path $Exe)) { throw "Executable not found: $Exe" }
$Exe = (Resolve-Path $Exe).Path
$exeDir = Split-Path -Parent $Exe
$resolvedSoak = $SoakScript
if (-not $resolvedSoak) {
    foreach ($rel in '..\tools\netsoak\run_soak.ps1', '..\..\..\tools\netsoak\run_soak.ps1') {
        $cand = Join-Path $exeDir $rel
        if (Test-Path -LiteralPath $cand) { $resolvedSoak = (Resolve-Path -LiteralPath $cand).Path; break }
    }
}
if (-not $resolvedSoak) { $resolvedSoak = Join-Path $SunEngine 'tools\netsoak\run_soak.ps1' }
$resolvedData = if ($DataDir) { (Resolve-Path -LiteralPath $DataDir).Path } else { $SunGame }

$ResultsDir = Join-Path $BenchDir 'results'
if (-not $OutDir) { $OutDir = Join-Path $ResultsDir $Label }
New-Item -ItemType Directory -Force -Path $OutDir, $ScratchRoot | Out-Null

$CompareShotsPy = Join-Path $SunEngine 'tools\gpubench\compare_shots.py'
$ExeHasRollback = $false
try {
    $exeBytes = [System.IO.File]::ReadAllBytes($Exe)
    $needle = [System.Text.Encoding]::ASCII.GetBytes('HybridRollback')
    for ($i = 0; $i -le ($exeBytes.Length - $needle.Length); $i++) {
        if ($exeBytes[$i] -eq $needle[0]) {
            $match = $true
            for ($j = 1; $j -lt $needle.Length; $j++) {
                if ($exeBytes[$i + $j] -ne $needle[$j]) { $match = $false; break }
            }
            if ($match) { $ExeHasRollback = $true; break }
        }
    }
} catch {}

Add-Type -AssemblyName System.Drawing

function Test-BenchGates {
    param([string]$RunLabel, [object]$StepResult, [string]$ShotSubDir = '', [string]$RefSubName = '')
    $txtPath = Join-Path $ResultsDir "$RunLabel.txt"
    if ($StepResult.Exit -eq 0 -and (Test-Path -LiteralPath $txtPath)) {
        $sumLine = Select-String -Path $txtPath -Pattern '^BENCH_SUMMARY ' | Select-Object -Last 1
        if ($sumLine) {
            $l = $sumLine.Line
            if ($MinAvgFps -gt 0 -and $l -match 'avgfps=([\d.]+)' -and [double]$Matches[1] -lt $MinAvgFps) {
                Write-Warning "[$RunLabel] GATE FAIL: avgfps=$($Matches[1]) < MinAvgFps=$MinAvgFps"
                $StepResult.Exit = 3
            }
            if ($MaxP99Ms -gt 0 -and $l -match 'max_p99ms=([\d.]+)' -and [double]$Matches[1] -gt $MaxP99Ms) {
                Write-Warning "[$RunLabel] GATE FAIL: max_p99ms=$($Matches[1]) > MaxP99Ms=$MaxP99Ms"
                $StepResult.Exit = 3
            }
            if ($MaxVmemMb -gt 0 -and $l -match 'vmem_mb=([\d.]+)' -and [double]$Matches[1] -gt $MaxVmemMb) {
                Write-Warning "[$RunLabel] GATE FAIL: vmem_mb=$($Matches[1]) > MaxVmemMb=$MaxVmemMb"
                $StepResult.Exit = 3
            }
        }
    }
    if ($StepResult.Exit -eq 0 -and $ReferenceDir -and $ShotSubDir -and (Test-Path -LiteralPath $ShotSubDir) -and (Test-Path -LiteralPath $CompareShotsPy)) {
        $refFolder = Join-Path $ReferenceDir $RefSubName
        if (Test-Path -LiteralPath $refFolder) {
            & py -I $CompareShotsPy $ShotSubDir --reference $refFolder --tolerance $ShotTolerance --pixels $ShotMaxPixels | Out-Host
            if ($LASTEXITCODE -ne 0) {
                Write-Warning "[$RunLabel] SHOT DIFF GATE FAIL against $refFolder"
                $StepResult.Exit = 4
            }
        }
    }
}

function Convert-BmpSet {
    param([string]$SrcDir, [hashtable]$RenameMap, [string]$DestDir)
    $converted = @()
    if (-not (Test-Path $SrcDir)) { return $converted }
    foreach ($bmp in Get-ChildItem $SrcDir -Filter '*.bmp' | Sort-Object Name) {
        $base = $bmp.BaseName
        $outName = if ($RenameMap.ContainsKey($base)) { $RenameMap[$base] } else { "$base.png" }
        $dstPng = Join-Path $DestDir $outName
        $img = [System.Drawing.Bitmap]::FromFile($bmp.FullName)
        $img.Save($dstPng, [System.Drawing.Imaging.ImageFormat]::Png)
        $img.Dispose()
        $converted += $dstPng
    }
    foreach ($png in Get-ChildItem $SrcDir -Filter '*.png' -ErrorAction SilentlyContinue | Sort-Object Name) {
        $base = $png.BaseName
        $outName = if ($RenameMap.ContainsKey($base)) { $RenameMap[$base] } else { $png.Name }
        $dstPng = Join-Path $DestDir $outName
        if ($png.FullName -ine $dstPng) {
            Copy-Item $png.FullName $dstPng -Force
        }
        if ($converted -notcontains $dstPng) { $converted += $dstPng }
    }
    return $converted
}

function Invoke-IsoStep {
    param([string]$StepName, [string[]]$IsoArgs)
    Write-Host ""
    Write-Host "=== [$Label/$StepName] ==="
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Runner @IsoArgs | Out-Host
    $code = $LASTEXITCODE
    $sw.Stop()
    return [pscustomobject]@{
        Step    = $StepName
        Exit    = $code
        Elapsed = [math]::Round($sw.Elapsed.TotalSeconds, 2)
    }
}

$summary = @()
$wanted = @($Suites | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim().ToLowerInvariant() } | Where-Object { $_ })

# 1. In-engine DevSuite (32/32 contracts + 6 net benches)
if ($wanted -contains 'devbench') {
    $r = Invoke-IsoStep 'devbench' @(
        '-Kind', 'script',
        '-Script', (Join-Path $BenchDir 'run_devbench.ps1'),
        '-Exe', $Exe,
        '-Label', "${Label}_devbench",
        '-TimeoutSec', '120',
        '-ScratchDir', (Join-Path $ScratchRoot "${Label}_devbench"),
        '-OutDir', $OutDir
    )
    $summary += $r
}

# 2. Shell visuals (-SHELLSHOT): PREVIEW_NETWORK, PREVIEW_ARCHIVE, Options Developer & DevBench modal
if ($wanted -contains 'shell') {
    $shellOut = Join-Path $OutDir 'shell'
    New-Item -ItemType Directory -Force -Path $shellOut | Out-Null
    $r = Invoke-IsoStep 'shell' @(
        '-Kind', 'script',
        '-Script', (Join-Path $BenchDir 'run_shellshot.ps1'),
        '-Exe', $Exe,
        '-Label', "${Label}_shell",
        '-TimeoutSec', '180',
        '-ScratchDir', (Join-Path $ScratchRoot "${Label}_shell"),
        '-OutDir', $shellOut
    )
    $summary += $r
    Convert-BmpSet -SrcDir $shellOut -RenameMap @{
        'menu_network_1920x1080'     = 'shell_network.png'
        'menu_archive_1920x1080'     = 'shell_archive.png'
        'options_dev_1920x1080'      = 'shell_dev_options.png'
        'options_devbench_1920x1080' = 'shell_devbench_modal.png'
    } -DestDir $OutDir | Out-Null
}

# 3. Lighting & VFX (Powered Night GALITE street-lamp pools on snow & dirt, GASPOT spotlight, Crate FX, Dawn Ground Mist + Live HUD)
if ($wanted -contains 'lighting') {
    $runLabel = "${Label}_lighting"
    $gameDir = Join-Path $ScratchRoot $runLabel
    $shotSubDir = Join-Path $ResultsDir "${runLabel}_shots"
    if (Test-Path $shotSubDir) { Remove-Item $shotSubDir -Recurse -Force -ErrorAction SilentlyContinue }
    $benchExtra = @(
        'RevealAll=yes',
        'ShotLag=1',
        'Zoom=2',
        'CrateDemo=0:0:46:80:115',
        'Place0=GACNST:111:48:0',
        'Place1=GAPOWR:108:45:0',
        'Place2=GAPOWR:108:51:0',
        'Place3=GAPOWR:114:45:0',
        'Place4=GARADR:115:50:0',
        'Place5=GASPOT:112:44:0',
        'Place6=GALITE:106:48:0:0',
        'Place7=GALITE:103:51:0:2',
        'ShotWx0=Temperate:None:0:22:3',
        'ShotWx1=Temperate:None:0:22:3',
        'ShotWx2=Temperate:None:0:22:3',
        'ShotWx3=Temperate:GroundMist:85:6:3'
    ) -join ','
    $r = Invoke-IsoStep 'lighting' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $runLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $gameDir,
        '-Map', 'springs.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '16',
        '-Frames', '300',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '47,81,116,290',
        '-ShotViews', '902:0,902:1,902:2,902:0',
        '-WeatherIni', 'DayNight=yes,StartHour=22,Environment=Temperate',
        '-BenchExtra', $benchExtra
    )
    Test-BenchGates -RunLabel $runLabel -StepResult $r -ShotSubDir $shotSubDir -RefSubName 'lighting_shots'
    $summary += $r
    Convert-BmpSet -SrcDir $shotSubDir -RenameMap @{
        'VIEWDIAG_0' = 'crate_appear_night.png'
        'VIEWDIAG_1' = 'crate_capture_night.png'
        'VIEWDIAG_2' = 'crate_disappear_night.png'
        'VIEWDIAG_3' = 'lighting_dawn_mist_lamps.png'
    } -DestDir $OutDir | Out-Null

    # 3b. Dedicated Night GALITE Ground-Tinting & 1.5x Feathered Radius Showcase
    $lampLabel = "${Label}_lampposts"
    $lampGame = Join-Path $ScratchRoot $lampLabel
    $lampShots = Join-Path $ResultsDir "${lampLabel}_shots"
    if (Test-Path $lampShots) { Remove-Item $lampShots -Recurse -Force -ErrorAction SilentlyContinue }
    $lampExtra = @(
        'RevealAll=yes',
        'ShotFull=yes',
        'ShotLag=1',
        'Zoom=2',
        'Place0=GACNST:64:108:0',
        'Place1=GAPOWR:61:106:0',
        'Place2=GAPOWR:61:110:0',
        'Place3=GAPOWR:64:105:0',
        'Place4=GALITE:71:113:0:0',
        'Place5=GALITE:77:115:0:2',
        'Place6=GALITE:83:117:0:1',
        'ShotWx0=Temperate:None:0:23:3'
    ) -join ','
    $rLamp = Invoke-IsoStep 'lighting_posts' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $lampLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $lampGame,
        '-Map', 'terrace.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '6',
        '-Frames', '90',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '70',
        '-ShotViews', '76:115',
        '-WeatherIni', 'DayNight=yes,StartHour=23,Environment=Temperate',
        '-BenchExtra', $lampExtra
    )
    Test-BenchGates -RunLabel $lampLabel -StepResult $rLamp -ShotSubDir $lampShots -RefSubName 'lampposts_shots'
    $summary += $rLamp
    Convert-BmpSet -SrcDir $lampShots -RenameMap @{
        'VIEWDIAG_0' = 'lighting_galite_tinting_night.png'
    } -DestDir $OutDir | Out-Null
}

# 4. Extreme Night GPU Lighting Stress Test (168 multi-palette GALITE posts + 24 sweeping GASPOT shadow cones + 40 night combat vehicles)
if ($wanted -contains 'lightstress') {
    $lsLabel = "${Label}_lightstress"
    $lsGame = Join-Path $ScratchRoot $lsLabel
    $lsShots = Join-Path $ResultsDir "${lsLabel}_shots"
    if (Test-Path $lsShots) { Remove-Item $lsShots -Recurse -Force -ErrorAction SilentlyContinue }
    $lsExtra = @(
        'RevealAll=yes',
        'ShotFull=yes',
        'ShotLag=1',
        'LightStress=168:24:84:112:24:10',
        'ShotWx0=Temperate:None:0:23:3:4'
    ) -join ','
    $rLs = Invoke-IsoStep 'lightstress' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $lsLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $lsGame,
        '-Map', 'terrace.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '8',
        '-Frames', '150',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '135',
        '-ShotViews', '84:112',
        '-WeatherIni', 'DayNight=yes,StartHour=23,Environment=Temperate',
        '-BenchExtra', $lsExtra
    )
    Test-BenchGates -RunLabel $lsLabel -StepResult $rLs -ShotSubDir $lsShots -RefSubName 'lightstress_shots'
    $summary += $rLs
    Convert-BmpSet -SrcDir $lsShots -RenameMap @{
        'VIEWDIAG_0' = 'lightstress_night_arena.png'
    } -DestDir $OutDir | Out-Null
}

# 5. Structure & Base-Defense Fortress Stress Test (210+ multi-faction structures, slanted bars, ghosts, Firestorm, turrets, C4 collapses)
if ($wanted -contains 'structures') {
    $stLabel = "${Label}_structures"
    $stGame = Join-Path $ScratchRoot $stLabel
    $stShots = Join-Path $ResultsDir "${stLabel}_shots"
    if (Test-Path $stShots) { Remove-Item $stShots -Recurse -Force -ErrorAction SilentlyContinue }
    $stExtra = @(
        'RevealAll=yes',
        'ShotFull=yes',
        'ShotLag=1',
        'StructStress=210:84:112:26:12'
    ) -join ','
    $rSt = Invoke-IsoStep 'structures' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $stLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $stGame,
        '-Map', 'terrace.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '10',
        '-Frames', '180',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '70,165',
        '-ShotViews', '84:112,84:112',
        '-WeatherIni', 'DayNight=yes,StartHour=15,Environment=Temperate',
        '-BenchExtra', $stExtra
    )
    $stLogPath = Join-Path $ResultsDir "$stLabel.log"
    if ($rSt.Exit -eq 0 -and (Test-Path -LiteralPath $stLogPath)) {
        $stTick = Select-String -Path $stLogPath -Pattern '\[VIEWDIAG\] struct_stress_tick .* power_off=(\d+) .* pwr_out=(\d+) pwr_drain=(\d+)' | Select-Object -Last 1
        if ($stTick) {
            $pOff = [int]$stTick.Matches[0].Groups[1].Value
            $pOut = [int]$stTick.Matches[0].Groups[2].Value
            $pDrn = [int]$stTick.Matches[0].Groups[3].Value
            if ($pOut -lt $pDrn -or $pOff -le 0) {
                Write-Warning "[$stLabel] StructStress power check failed (pwr_out=$pOut pwr_drain=$pDrn power_off=$pOff)"
                $rSt.Exit = 2
            }
        }
    }
    Test-BenchGates -RunLabel $stLabel -StepResult $rSt -ShotSubDir $stShots -RefSubName 'structures_shots'
    $summary += $rSt
    Convert-BmpSet -SrcDir $stShots -RenameMap @{
        'VIEWDIAG_0' = 'structures_fortress_bars.png'
        'VIEWDIAG_1' = 'structures_combat_collapse.png'
    } -DestDir $OutDir | Out-Null
}

# 6. Weather: Thunderstorm Rain (HarmlessStrike), Active Ion Storm (IonStrike), & Firestorm Mutated Environment + Universal Gaussian Clouds
if ($wanted -contains 'weather') {
    $rainLabel = "${Label}_weather_rain"
    $rainGame = Join-Path $ScratchRoot $rainLabel
    $rainShots = Join-Path $ResultsDir "${rainLabel}_shots"
    if (Test-Path $rainShots) { Remove-Item $rainShots -Recurse -Force -ErrorAction SilentlyContinue }
    $rRain = Invoke-IsoStep 'weather_rain' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $rainLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $rainGame,
        '-Map', 'terrace.map',
        '-Seed', '12345',
        '-AIPlayers', '1',
        '-UnitCount', '8',
        '-Frames', '205',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Shots',
        '-ShotFrames', '189',
        '-ShotViews', '166:112',
        '-WeatherIni', 'DayNight=yes,StartHour=21,Environment=Temperate,Type=Rain,Intensity=90',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1,HarmlessStrike0=166:112:189'
    )
    Test-BenchGates -RunLabel $rainLabel -StepResult $rRain -ShotSubDir $rainShots -RefSubName 'weather_rain_shots'
    $summary += $rRain
    Convert-BmpSet -SrcDir $rainShots -RenameMap @{
        'VIEWDIAG_0' = 'weather_thunderstorm_bolt.png'
    } -DestDir $OutDir | Out-Null

    $ionLabel = "${Label}_weather_ion"
    $ionGame = Join-Path $ScratchRoot $ionLabel
    $ionShots = Join-Path $ResultsDir "${ionLabel}_shots"
    if (Test-Path $ionShots) { Remove-Item $ionShots -Recurse -Force -ErrorAction SilentlyContinue }
    $rIon = Invoke-IsoStep 'weather_ion' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $ionLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $ionGame,
        '-Map', 'terrace.map',
        '-Seed', '12345',
        '-AIPlayers', '1',
        '-UnitCount', '8',
        '-Frames', '205',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Shots',
        '-ShotFrames', '189',
        '-ShotViews', '155:114',
        '-WeatherIni', 'DayNight=yes,StartHour=21,Environment=Temperate,Type=IonStorm,Intensity=100',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1,IonStrike0=158:115:189,IonStrike1=151:114:189'
    )
    Test-BenchGates -RunLabel $ionLabel -StepResult $rIon -ShotSubDir $ionShots -RefSubName 'weather_ion_shots'
    $summary += $rIon
    Convert-BmpSet -SrcDir $ionShots -RenameMap @{
        'VIEWDIAG_0' = 'weather_ion_storm_strike.png'
    } -DestDir $OutDir | Out-Null

    $mutLabel = "${Label}_weather_mutated"
    $mutGame = Join-Path $ScratchRoot $mutLabel
    $mutShots = Join-Path $ResultsDir "${mutLabel}_shots"
    if (Test-Path $mutShots) { Remove-Item $mutShots -Recurse -Force -ErrorAction SilentlyContinue }
    $rMut = Invoke-IsoStep 'weather_mutated' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $mutLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $mutGame,
        '-Map', 'tiers.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '10',
        '-Frames', '180',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Shots',
        '-ShotFrames', '150',
        '-ShotViews', '56:60',
        '-WeatherIni', 'DayNight=yes,StartHour=10,Environment=Auto,Type=Auto',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1'
    )
    Test-BenchGates -RunLabel $mutLabel -StepResult $rMut -ShotSubDir $mutShots -RefSubName 'weather_mutated_shots'
    $summary += $rMut
    Convert-BmpSet -SrcDir $mutShots -RenameMap @{
        'VIEWDIAG_0' = 'weather_mutated_tiers_head.png'
    } -DestDir $OutDir | Out-Null

    $mut2Label = "${Label}_weather_mutated_lworld"
    $mut2Game = Join-Path $ScratchRoot $mut2Label
    $mut2Shots = Join-Path $ResultsDir "${mut2Label}_shots"
    if (Test-Path $mut2Shots) { Remove-Item $mut2Shots -Recurse -Force -ErrorAction SilentlyContinue }
    $rMut2 = Invoke-IsoStep 'weather_mutated_2' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $mut2Label,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $mut2Game,
        '-Map', '1lworld7.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '10',
        '-Frames', '180',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Shots',
        '-ShotFrames', '150',
        '-ShotViews', '124:120',
        '-WeatherIni', 'DayNight=yes,StartHour=10,Environment=Auto,Type=Auto',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1'
    )
    Test-BenchGates -RunLabel $mut2Label -StepResult $rMut2 -ShotSubDir $mut2Shots -RefSubName 'weather_mutated_lworld_shots'
    $summary += $rMut2
    Convert-BmpSet -SrcDir $mut2Shots -RenameMap @{
        'VIEWDIAG_0' = 'weather_mutated_1lworld7_head.png'
    } -DestDir $OutDir | Out-Null
}

# 7. Extreme ~3,024-Unit No-Cap Combined-Arms Warzone (Phase 1 Convoy Convergence -> Phase 2 All-Out Artillery/Sonic/Flame/Missile Combat at 4K)
if ($wanted -contains 'density') {
    $densLabel = "${Label}_density"
    $densGame = Join-Path $ScratchRoot $densLabel
    $densShots = Join-Path $ResultsDir "${densLabel}_shots"
    if (Test-Path $densShots) { Remove-Item $densShots -Recurse -Force -ErrorAction SilentlyContinue }
    $rDens = Invoke-IsoStep 'density' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $densLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $densGame,
        '-Map', 'terrace.map',
        '-Seed', '1',
        '-AIPlayers', '3',
        '-UnitCount', '36',
        '-Frames', '265',
        '-RenderWidth', '3840',
        '-RenderHeight', '2160',
        '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '55,215',
        '-ShotViews', '84:112,84:112',
        '-WeatherIni', 'DayNight=yes,StartHour=16,Environment=Temperate',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1,MassBattle=720:84:112:14:15'
    )
    Test-BenchGates -RunLabel $densLabel -StepResult $rDens -ShotSubDir $densShots -RefSubName 'density_shots'
    $summary += $rDens
    Convert-BmpSet -SrcDir $densShots -RenameMap @{
        'VIEWDIAG_0' = 'density_crowd_convoy.png'
        'VIEWDIAG_1' = 'density_combat_warzone.png'
    } -DestDir $OutDir | Out-Null
}

# 8. Campaign Stability & Mid-Mission Save/Load Round-Trip Sweep across all 4 Campaigns (TS GDI, TS Nod, Firestorm GDI, Firestorm Nod)
if ($wanted -contains 'campaign') {
    $missions = @(
        @{ Key = 'gdi1a';   Scenario = 'GDI1A.MAP';   ID = '0'; FS = 'no'  },
        @{ Key = 'nod1a';   Scenario = 'NOD1A.MAP';   ID = '1'; FS = 'no'  },
        @{ Key = 'fsgdi01'; Scenario = 'FSGDI01.MAP'; ID = '2'; FS = 'yes' },
        @{ Key = 'fsnod01'; Scenario = 'FSNOD01.MAP'; ID = '3'; FS = 'yes' }
    )
    foreach ($m in $missions) {
        $cStep = "campaign_$($m.Key)"
        $cLabel = "${Label}_$cStep"
        $cGame = Join-Path $ScratchRoot $cLabel
        $cShots = Join-Path $ResultsDir "${cLabel}_shots"
        if (Test-Path $cShots) { Remove-Item $cShots -Recurse -Force -ErrorAction SilentlyContinue }
        $cExtra = 'SkipMovies=yes,CampaignProbe=yes,RevealAll=yes,ShotFull=yes,ShotLag=1,SaveLoadFrame=70:95'
        $rCamp = Invoke-IsoStep $cStep @(
            '-Kind', 'bench',
            '-Exe', $Exe,
            '-Label', $cLabel,
            '-TimeoutSec', "$TimeoutSec",
            '-GameDir', $cGame,
            '-CampaignScenario', $m.Scenario,
            '-CampaignID', $m.ID,
            '-CampaignFirestorm', $m.FS,
            '-Seed', '1',
            '-Frames', '150',
            '-RenderWidth', '1920',
            '-RenderHeight', '1080',
            '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
            '-Shots',
            '-ShotFrames', '130',
            '-BenchExtra', $cExtra
        )
        $cLogPath = Join-Path $ResultsDir "$cLabel.log"
        if ($rCamp.Exit -eq 0 -and (Test-Path $cLogPath)) {
            $saveOk = Select-String -Path $cLogPath -Pattern '\[VIEWDIAG\] saveload_save .* ok=1' -Quiet
            $loadOk = Select-String -Path $cLogPath -Pattern '\[VIEWDIAG\] saveload_load .* ok=1' -Quiet
            $doneOk = Select-String -Path $cLogPath -Pattern 'BENCH_DONE' -Quiet
            if (-not ($saveOk -and $loadOk -and $doneOk)) {
                Write-Warning "[$cLabel] Save/Load round-trip check failed (saveOk=$saveOk loadOk=$loadOk doneOk=$doneOk)"
                $rCamp.Exit = 2
            }
        }
        Test-BenchGates -RunLabel $cLabel -StepResult $rCamp -ShotSubDir $cShots -RefSubName "${cStep}_shots"
        $summary += $rCamp
        Convert-BmpSet -SrcDir $cShots -RenameMap @{
            'VIEWDIAG_0' = "campaign_$($m.Key)_postload.png"
        } -DestDir $OutDir | Out-Null
    }
}

# 9. Combined-Arms Multi-Domain Stress (Scrolling + FogOfWar + Water/Bridges/Tunnels/Air/Subterranean/Stealth/Superweapons/EMP)
if ($wanted -contains 'combined_arms') {
    $caLabel = "${Label}_combined_arms"
    $caGame = Join-Path $ScratchRoot $caLabel
    $caShots = Join-Path $ResultsDir "${caLabel}_shots"
    if (Test-Path $caShots) { Remove-Item $caShots -Recurse -Force -ErrorAction SilentlyContinue }
    $caExtra = @(
        'ShotFull=yes',
        'ShotLag=1',
        'CombinedArms=147:125:22:15',
        'BridgeTest0=146:83:140:260'
    ) -join ','
    $rCa = Invoke-IsoStep 'combined_arms' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $caLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $caGame,
        '-Map', 'arivruns.map',
        '-Seed', '1',
        '-AIPlayers', '3',
        '-UnitCount', '12',
        '-FogOfWar', 'yes',
        '-ScrollPath',
        '-ScrollSpeed', '8',
        '-Frames', '420',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '115,215,310',
        '-WeatherIni', 'DayNight=yes,StartHour=14,Environment=Temperate',
        '-BenchExtra', $caExtra
    )
    $caLogPath = Join-Path $ResultsDir "$caLabel.log"
    if ($rCa.Exit -eq 0 -and (Test-Path -LiteralPath $caLogPath)) {
        $caSpawned = Select-String -Path $caLogPath -Pattern '\[VIEWDIAG\] combined_arms_spawned ' -Quiet
        $caTick = Select-String -Path $caLogPath -Pattern '\[VIEWDIAG\] combined_arms_tick ' -Quiet
        if (-not ($caSpawned -and $caTick)) {
            Write-Warning "[$caLabel] CombinedArms telemetry missing (spawned=$caSpawned tick=$caTick)"
            $rCa.Exit = 2
        }
    }
    Test-BenchGates -RunLabel $caLabel -StepResult $rCa -ShotSubDir $caShots -RefSubName 'combined_arms_shots'
    $summary += $rCa
    Convert-BmpSet -SrcDir $caShots -RenameMap @{
        'VIEWDIAG_0' = 'combined_arms_emp_air.png'
        'VIEWDIAG_1' = 'combined_arms_ion_water.png'
        'VIEWDIAG_2' = 'combined_arms_cluster_bridge.png'
    } -DestDir $OutDir | Out-Null
}

# 10. Biomes, Fast Day/Night Relight Glide & Developer Zoom Scaler Filters (+ VisualModeToggle)
if ($wanted -contains 'biomes_filters') {
    # 10a. Snow Blizzard + Scroll
    $snLabel = "${Label}_biomes_snow"
    $snGame = Join-Path $ScratchRoot $snLabel
    $snShots = Join-Path $ResultsDir "${snLabel}_shots"
    if (Test-Path $snShots) { Remove-Item $snShots -Recurse -Force -ErrorAction SilentlyContinue }
    $rSn = Invoke-IsoStep 'biomes_snow' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $snLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $snGame,
        '-Map', 'permfrst.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '14',
        '-ScrollPath',
        '-ScrollSpeed', '6',
        '-Frames', '180',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Shots',
        '-ShotFrames', '150',
        '-WeatherIni', 'DayNight=yes,StartHour=14,Environment=Tundra,Type=Blizzard,Intensity=100',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1'
    )
    Test-BenchGates -RunLabel $snLabel -StepResult $rSn -ShotSubDir $snShots -RefSubName 'biomes_snow_shots'
    $summary += $rSn
    Convert-BmpSet -SrcDir $snShots -RenameMap @{ 'VIEWDIAG_0' = 'biomes_snow_blizzard.png' } -DestDir $OutDir | Out-Null

    # 10b. Desert Dust Storm + Fast Day/Night Relight Glide (DayLength=4 min from dawn hour 5)
    $dsLabel = "${Label}_biomes_desert_glide"
    $dsGame = Join-Path $ScratchRoot $dsLabel
    $dsShots = Join-Path $ResultsDir "${dsLabel}_shots"
    if (Test-Path $dsShots) { Remove-Item $dsShots -Recurse -Force -ErrorAction SilentlyContinue }
    $rDs = Invoke-IsoStep 'biomes_desert_glide' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $dsLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $dsGame,
        '-Map', 'g_canyon.map',
        '-Seed', '1',
        '-AIPlayers', '1',
        '-UnitCount', '14',
        '-ScrollPath',
        '-ScrollSpeed', '6',
        '-Frames', '300',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-Shots',
        '-ShotFrames', '80,260',
        '-WeatherIni', 'DayNight=yes,StartHour=5,DayLength=4,Environment=Desert,Type=DustStorm,Intensity=95',
        '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1'
    )
    Test-BenchGates -RunLabel $dsLabel -StepResult $rDs -ShotSubDir $dsShots -RefSubName 'biomes_desert_shots'
    $summary += $rDs
    Convert-BmpSet -SrcDir $dsShots -RenameMap @{
        'VIEWDIAG_0' = 'biomes_desert_dawn.png'
        'VIEWDIAG_1' = 'biomes_desert_day_glide.png'
    } -DestDir $OutDir | Out-Null

    # 10c. Representative Zoom Scaler Shader Families (Lanczos2, xBRZ + VisualModeToggle, HQ4x)
    $zoomCases = @(
        @{ Key = 'lanczos2'; Scaler = 'Lanczos2'; Extra = 'RevealAll=yes,ShotFull=yes,ShotLag=1,Zoom=2' },
        @{ Key = 'xbrz';     Scaler = 'xBRZ';     Extra = 'RevealAll=yes,ShotFull=yes,ShotLag=1,Zoom=2,VisualModeToggle=75' },
        @{ Key = 'hq4x';     Scaler = 'HQ4x';     Extra = 'RevealAll=yes,ShotFull=yes,ShotLag=1,Zoom=2' }
    )
    foreach ($zc in $zoomCases) {
        $zStep = "zoom_$($zc.Key)"
        $zLabel = "${Label}_$zStep"
        $zGame = Join-Path $ScratchRoot $zLabel
        $zShots = Join-Path $ResultsDir "${zLabel}_shots"
        if (Test-Path $zShots) { Remove-Item $zShots -Recurse -Force -ErrorAction SilentlyContinue }
        $rZ = Invoke-IsoStep $zStep @(
            '-Kind', 'bench',
            '-Exe', $Exe,
            '-Label', $zLabel,
            '-TimeoutSec', "$TimeoutSec",
            '-GameDir', $zGame,
            '-Map', 'terrace.map',
            '-Seed', '1',
            '-AIPlayers', '1',
            '-UnitCount', '20',
            '-Frames', '130',
            '-RenderWidth', '1920',
            '-RenderHeight', '1080',
            '-IniSet', "Video/WindowWidth=1920,Video/WindowHeight=1080,Debug/Developer=yes,Developer/WorldScaler=$($zc.Scaler),Developer/WorldSharpen=35",
            '-Player',
            '-Shots',
            '-ShotFrames', '60,110',
            '-ShotViews', '84:112,84:112',
            '-WeatherIni', 'DayNight=yes,StartHour=15,Environment=Temperate',
            '-BenchExtra', $zc.Extra
        )
        Test-BenchGates -RunLabel $zLabel -StepResult $rZ -ShotSubDir $zShots -RefSubName "${zStep}_shots"
        $summary += $rZ
        Convert-BmpSet -SrcDir $zShots -RenameMap @{
            'VIEWDIAG_0' = "zoom_$($zc.Key)_before.png"
            'VIEWDIAG_1' = "zoom_$($zc.Key)_after.png"
        } -DestDir $OutDir | Out-Null
    }
}

# 11. Multi-Backend Renderer Parity & GPU Timing Matrix (D3D11=1, D3D12=2, Vulkan=3)
if ($wanted -contains 'renderers') {
    $rendererNames = @{ 0 = 'auto'; 1 = 'd3d11'; 2 = 'd3d12'; 3 = 'vulkan'; 4 = 'opengl' }
    foreach ($rid in $Renderers) {
        $rName = if ($rendererNames.ContainsKey($rid)) { $rendererNames[$rid] } else { "r$rid" }
        $rStep = "renderer_$rName"
        $rLabel = "${Label}_$rStep"
        $rGame = Join-Path $ScratchRoot $rLabel
        $rShots = Join-Path $ResultsDir "${rLabel}_shots"
        if (Test-Path $rShots) { Remove-Item $rShots -Recurse -Force -ErrorAction SilentlyContinue }
        $rRend = Invoke-IsoStep $rStep @(
            '-Kind', 'bench',
            '-Exe', $Exe,
            '-Label', $rLabel,
            '-TimeoutSec', "$TimeoutSec",
            '-GameDir', $rGame,
            '-Map', 'terrace.map',
            '-Seed', '1',
            '-AIPlayers', '2',
            '-UnitCount', '18',
            '-ScrollPath',
            '-ScrollSpeed', '6',
            '-Renderer', "$rid",
            '-Frames', '160',
            '-RenderWidth', '1920',
            '-RenderHeight', '1080',
            '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
            '-Player',
            '-Shots',
            '-ShotFrames', '130',
            '-ShotViews', '84:112',
            '-WeatherIni', 'DayNight=yes,StartHour=21,Environment=Temperate',
            '-BenchExtra', 'RevealAll=yes,ShotFull=yes,ShotLag=1,LightStress=40:6:84:112:18:10'
        )
        Test-BenchGates -RunLabel $rLabel -StepResult $rRend -ShotSubDir $rShots -RefSubName "${rStep}_shots"
        $summary += $rRend
        Convert-BmpSet -SrcDir $rShots -RenameMap @{ 'VIEWDIAG_0' = "renderer_${rName}.png" } -DestDir $OutDir | Out-Null
    }
}

# 12. Heavy Mid-Battle Save/Load Round-Trip (MassBattle + CombinedArms + Aircraft + Projectiles + Firestorm)
if ($wanted -contains 'combat_saveload') {
    $csLabel = "${Label}_combat_saveload"
    $csGame = Join-Path $ScratchRoot $csLabel
    $csShots = Join-Path $ResultsDir "${csLabel}_shots"
    if (Test-Path $csShots) { Remove-Item $csShots -Recurse -Force -ErrorAction SilentlyContinue }
    $csExtra = @(
        'RevealAll=yes',
        'ShotFull=yes',
        'ShotLag=1',
        'MassBattle=120:84:112:14:15',
        'CombinedArms=84:112:18:20',
        'ForceFirestorm=yes',
        'SaveLoadFrame=100:125'
    ) -join ','
    $rCs = Invoke-IsoStep 'combat_saveload' @(
        '-Kind', 'bench',
        '-Exe', $Exe,
        '-Label', $csLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-GameDir', $csGame,
        '-Map', 'terrace.map',
        '-Seed', '1',
        '-AIPlayers', '3',
        '-UnitCount', '12',
        '-Frames', '180',
        '-RenderWidth', '1920',
        '-RenderHeight', '1080',
        '-IniSet', 'Video/WindowWidth=1920,Video/WindowHeight=1080',
        '-Player',
        '-Shots',
        '-ShotFrames', '95,155',
        '-ShotViews', '84:112,84:112',
        '-WeatherIni', 'DayNight=yes,StartHour=16,Environment=Temperate',
        '-BenchExtra', $csExtra
    )
    $csLogPath = Join-Path $ResultsDir "$csLabel.log"
    if ($rCs.Exit -eq 0 -and (Test-Path -LiteralPath $csLogPath)) {
        $saveMatch = Select-String -Path $csLogPath -Pattern '\[VIEWDIAG\] saveload_save frame=(\d+) .* ok=1 units=(\d+) inf=(\d+) bld=(\d+) air=(\d+)' | Select-Object -Last 1
        $loadMatch = Select-String -Path $csLogPath -Pattern '\[VIEWDIAG\] saveload_load ask_frame=\d+ restored_frame=(\d+) .* ok=1 units=(\d+) inf=(\d+) bld=(\d+) air=(\d+)' | Select-Object -Last 1
        $postOk = Select-String -Path $csLogPath -Pattern '\[VIEWDIAG\] saveload_post ' -Quiet
        $doneOk = Select-String -Path $csLogPath -Pattern 'BENCH_DONE' -Quiet
        $countsOk = $false
        if ($saveMatch -and $loadMatch) {
            $sg = $saveMatch.Matches[0].Groups; $lg = $loadMatch.Matches[0].Groups
            $countsOk = ($sg[1].Value -eq $lg[1].Value) -and ($sg[2].Value -eq $lg[2].Value) -and ($sg[3].Value -eq $lg[3].Value) -and ($sg[4].Value -eq $lg[4].Value) -and ($sg[5].Value -eq $lg[5].Value)
        }
        if (-not ($saveMatch -and $loadMatch -and $countsOk -and $postOk -and $doneOk)) {
            Write-Warning "[$csLabel] Mid-battle Save/Load check failed (save=$([bool]$saveMatch) load=$([bool]$loadMatch) countsMatch=$countsOk post=$postOk done=$doneOk)"
            $rCs.Exit = 2
        }
    }
    Test-BenchGates -RunLabel $csLabel -StepResult $rCs -ShotSubDir $csShots -RefSubName 'combat_saveload_shots'
    $summary += $rCs
    Convert-BmpSet -SrcDir $csShots -RenameMap @{
        'VIEWDIAG_0' = 'combat_saveload_presave.png'
        'VIEWDIAG_1' = 'combat_saveload_postload.png'
    } -DestDir $OutDir | Out-Null
}

# 13. Live Networked MassBattle Stress Soak (2P+2AI + HeapFill; HybridRollback when supported by exe, else Lockstep)
if ($wanted -contains 'rollback_density') {
    $rbLabel = "${Label}_rollback_density"
    $soakRoot = Join-Path $ScratchRoot 'soak'
    $rbArgs = @(
        '-Kind', 'soak',
        '-SoakScript', $resolvedSoak,
        '-Exe', $Exe,
        '-Label', $rbLabel,
        '-TimeoutSec', "$TimeoutSec",
        '-ResultsDir', $ResultsDir,
        '-WorkRoot', $soakRoot,
        '-GameDir', $resolvedData,
        '-Instances', '2',
        '-AIPlayers', '2',
        '-Map', 'terrace.map',
        '-Seed', '1',
        '-UnitCount', '36',
        '-Frames', '300',
        '-Delay', '50',
        '-Jitter', '15',
        '-Loss', '5',
        '-InjectEvery', '25',
        '-HeapFill', 'CD,00',
        '-MassBattle', '240:84:112:14:15',
        '-BenchExtra', 'RevealAll=yes',
        '-Renderer', '1',
        '-WindowWidth', '640',
        '-WindowHeight', '480',
        '-RenderWidth', '640',
        '-RenderHeight', '480'
    )
    if ($ExeHasRollback) {
        $rbArgs += @('-NetcodeMode', 'HybridRollback', '-InjectRich', '-RequireRollbacks')
    }
    $rRb = Invoke-IsoStep 'rollback_density' $rbArgs
    $summary += $rRb
}

# 14. 4-Player Full-Mesh HeapFill Determinism + Loss/Jitter/Reorder + MassBattle + Mid-Battle Drop Soak
if ($wanted -contains 'soak_4p_heapfill') {
    $s4Label = "${Label}_soak_4p_heapfill"
    $soakRoot = Join-Path $ScratchRoot 'soak'
    $s4Args = @(
        '-Kind', 'soak',
        '-SoakScript', $resolvedSoak,
        '-Exe', $Exe,
        '-Label', $s4Label,
        '-TimeoutSec', "$TimeoutSec",
        '-ResultsDir', $ResultsDir,
        '-WorkRoot', $soakRoot,
        '-GameDir', $resolvedData,
        '-Instances', '4',
        '-AIPlayers', '2',
        '-Map', 'terrace.map',
        '-Seed', '77',
        '-UnitCount', '16',
        '-Frames', '360',
        '-Delay', '60',
        '-Jitter', '20',
        '-Loss', '10',
        '-Reorder', '5',
        '-InjectEvery', '25',
        '-HeapFill', 'CD,00,AB,5A',
        '-DropInstance', '3',
        '-DropAfterSec', '45',
        '-ReconnectTicks', '300',
        '-MassBattle', '60:84:112:14:15',
        '-BenchExtra', 'RevealAll=yes',
        '-Renderer', '1',
        '-WindowWidth', '640',
        '-WindowHeight', '480',
        '-RenderWidth', '640',
        '-RenderHeight', '480'
    )
    if ($ExeHasRollback) {
        $s4Args += @('-NetcodeMode', 'HybridRollback', '-InjectRich')
    }
    $rS4 = Invoke-IsoStep 'soak_4p_heapfill' $s4Args
    $summary += $rS4
}

# Aggregate results & bench telemetry
$reportLines = @(
    "OpenTS Unified Stress, Combat & Campaign Stability Report ($Label)"
    "Exe: $Exe"
    "Timestamp: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
    ""
    "Step Results:"
)
$allOk = $true
foreach ($row in $summary) {
    $status = if ($row.Exit -eq 0) { 'PASS' } else { 'FAIL'; $allOk = $false }
    $reportLines += ("  {0,-22} {1,-4} (exit={2}, {3}s)" -f $row.Step, $status, $row.Exit, $row.Elapsed)
}

$reportLines += ""
$reportLines += "Bench & Stress Telemetry:"
foreach ($benchLog in Get-ChildItem $ResultsDir -Filter "${Label}_*.log" -ErrorAction SilentlyContinue | Sort-Object Name) {
    $bline = Select-String -Path $benchLog.FullName -Pattern 'BENCH_DONE' | Select-Object -Last 1
    if ($bline) {
        $reportLines += "  $($benchLog.Name): $($bline.Line.Trim())"
    }
    $txtPeer = [System.IO.Path]::ChangeExtension($benchLog.FullName, '.txt')
    if (Test-Path -LiteralPath $txtPeer) {
        $sumPeer = Select-String -Path $txtPeer -Pattern '^BENCH_SUMMARY ' | Select-Object -Last 1
        if ($sumPeer) {
            $reportLines += "    $($sumPeer.Line.Trim())"
        }
        $rendLine = Select-String -Path $txtPeer -Pattern 'Video: renderer is' | Select-Object -Last 1
        if ($rendLine) {
            $reportLines += "    $($rendLine.Line.Trim())"
        }
    }
    foreach ($sline in Select-String -Path $benchLog.FullName -Pattern '\[VIEWDIAG\] (saveload_save|saveload_load|saveload_post|struct_stress_spawned|struct_stress_tick|light_stress_spawned|light_stress_tick|mass_battle_spawned|mass_battle_tick|combined_arms_spawned|combined_arms_super|combined_arms_tick)' | Select-Object -Last 4) {
        $reportLines += "    $($sline.Line.Trim())"
    }
    $nline = Select-String -Path $benchLog.FullName -Pattern 'NETROLLBACK ' | Select-Object -Last 1
    if ($nline) {
        $reportLines += "    $($nline.Line.Trim())"
    }
}
foreach ($soakSuffix in 'rollback_density', 'soak_4p_heapfill') {
    $soakDir = Join-Path (Join-Path $ScratchRoot 'soak') "${Label}_${soakSuffix}"
    if (Test-Path -LiteralPath $soakDir) {
        foreach ($instLog in Get-ChildItem $soakDir -Filter 'inst*.log' -ErrorAction SilentlyContinue | Sort-Object Name) {
            $nline = Select-String -Path $instLog.FullName -Pattern 'NETROLLBACK ' | Select-Object -Last 1
            if ($nline) {
                $reportLines += "  ${Label}_${soakSuffix}/$($instLog.Name): $($nline.Line.Trim())"
            }
            $dline = Select-String -Path $instLog.FullName -Pattern 'Drop agreement:' | Select-Object -Last 1
            if ($dline) {
                $reportLines += "    ${soakSuffix}/$($instLog.Name): $($dline.Line.Trim())"
            }
            $mline = Select-String -Path $instLog.FullName -Pattern '\[VIEWDIAG\] (mass_battle_spawned|mass_battle_tick)' | Select-Object -Last 1
            if ($mline) {
                $reportLines += "    ${soakSuffix}/$($instLog.Name): $($mline.Line.Trim())"
            }
        }
    }
}

$summaryPath = Join-Path $OutDir 'STRESS_SUITE_REPORT.TXT'
Set-Content -Path $summaryPath -Value $reportLines -Encoding UTF8
Write-Host ""
$reportLines | ForEach-Object { Write-Host $_ }
if (-not $allOk) { exit 1 }
exit 0
