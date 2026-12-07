<#
  Unified visual, campaign stability, and stress test suite for OpenTS.
  Runs all domain stress scenarios inside run_isolated.ps1 (never touching the install folder or owner desktop):
    1. devbench    : In-engine 32-contract & 6-net-sim matrix (LIGHT/VFX, WEATHER, DENSITY, MOVEMENT, NET/SYNC)
    2. shell       : V2 shell UI & Developer report modal screenshots (-SHELLSHOT)
    3. lighting    : Night GALITE + GASPOT + Crate Appear/Capture/Disappear shader FX + Dawn Ground Mist + live Player HUD
    4. lightstress : Extreme Night GPU Light Arena (168 multi-tint GALITE posts + 24 sweeping GASPOT shadow cones + 40 night vehicles)
    5. structures  : 210+ multi-faction structure & base-defense fortress (slanted bars, damage ghosts, Firestorm, turrets, C4 collapses)
    6. weather     : Heavy Rain Thunderstorm (HarmlessStrike), Ion Storm (IonStrike), Firestorm Mutated Red-Zone grade + Gaussian clouds
    7. density     : ~3,024-unit 4-army combined-arms warzone (Phase 1 convoy convergence -> Phase 2 all-out artillery/sonic/flame/missile combat)
    8. campaign    : All 4 campaigns (GDI1A, NOD1A, FSGDI01, FSNOD01) with live mid-mission Save_Game -> Load_Game round-trip verification
#>
param(
    [string]$Exe = '',
    [string]$ScratchRoot = '',
    [string]$Label = 'stress_suite',
    [string]$OutDir = '',
    [string[]]$Suites = @('devbench', 'shell', 'lighting', 'lightstress', 'structures', 'weather', 'density', 'campaign'),
    [int]$TimeoutSec = 360
)
$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $BenchDir '..\paths.ps1')
if (-not $Exe) { $Exe = Join-Path $SunEngine 'build-x64\bin\Release\Game.exe' }
if (-not $ScratchRoot) { $ScratchRoot = Join-Path $SunWork '_scratch\stress_iso' }
$Runner = Join-Path $BenchDir 'run_isolated.ps1'
if (-not (Test-Path $Exe)) { throw "Executable not found: $Exe" }
$Exe = (Resolve-Path $Exe).Path

$ResultsDir = Join-Path $BenchDir 'results'
if (-not $OutDir) { $OutDir = Join-Path $ResultsDir $Label }
New-Item -ItemType Directory -Force -Path $OutDir, $ScratchRoot | Out-Null

Add-Type -AssemblyName System.Drawing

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
$wanted = @($Suites | ForEach-Object { $_.ToLowerInvariant() })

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
        $summary += $rCamp
        Convert-BmpSet -SrcDir $cShots -RenameMap @{
            'VIEWDIAG_0' = "campaign_$($m.Key)_postload.png"
        } -DestDir $OutDir | Out-Null
    }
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
    foreach ($sline in Select-String -Path $benchLog.FullName -Pattern '\[VIEWDIAG\] (saveload_save|saveload_load|saveload_post|struct_stress_spawned|struct_stress_tick|light_stress_spawned|light_stress_tick|mass_battle_spawned|mass_battle_tick)' | Select-Object -Last 3) {
        $reportLines += "    $($sline.Line.Trim())"
    }
}

$summaryPath = Join-Path $OutDir 'STRESS_SUITE_REPORT.TXT'
Set-Content -Path $summaryPath -Value $reportLines -Encoding UTF8
Write-Host ""
$reportLines | ForEach-Object { Write-Host $_ }
if (-not $allOk) { exit 1 }
exit 0
