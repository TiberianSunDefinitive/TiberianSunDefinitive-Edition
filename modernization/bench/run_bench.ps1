<#
  OpenTS unattended benchmark / frame-checksum harness.

  Do not run this directly: it starts the game, so it refuses to run anywhere but the private desktop that
  modernization\bench\run_isolated.ps1 makes:

    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind bench -Exe <Game.exe> -Label runA -Frames 1500

  Everything happens in a scratch folder (-GameDir, never the install): a copy of the exe, its SUN.INI, SPAWN.INI,
  spawnmap.ini, saved files and debug logs under <GameDir>\user. The install (-DataDir) is only read, through -DATADIR.
  It writes SPAWN.INI, launches the game with -SPAWN, waits for it to exit on its own (SPAWN.INI [Benchmark]
  BenchmarkFrames=N), then pulls the BENCH / SIMCRC / FCRC / BENCH_DONE lines out of the newest DEBUG_*.LOG into
  results\<Label>.txt and prints a summary, and exits with the game's exit code. The game draws only through the GPU world
  view, so the image check is the set of GPU frame images from -Shots (compare two sets with
  OpenTS-src\tools\gpubench\compare_shots.py); the simulation check is the SIMCRC/FCRC game= and sim= values.
  FCRC crc= hashes only the CPU-composited interface layer, not the world.

  Sound: a build that has the [Benchmark] Background key (written by this script when run_isolated.ps1 found it in the
  exe) opens no audio device. For an older build run_isolated.ps1 mutes only that process's own audio session and this
  script also sets the scratch SUN.INI volumes to 0. The system audio endpoint is never touched.
#>
param(
    [string]$Exe = '',
    [string]$GameDir = '',                                  # scratch folder for the exe and the run's files (default: <WORK>\_scratch\iso\SUN); never the install
    [string]$DataDir = '',                                  # the install (default: the game folder of paths.json): read only, passed as -DATADIR
    [int]$Frames = 3000,
    [string]$Label = ('run_' + (Get-Date -Format 'yyyyMMdd_HHmmss')),
    [int]$TimeoutSec = 900,
    [string]$Map = 'terrace.map',
    [int]$Seed = 12345,
    [int]$AIPlayers = 3,
    [switch]$NoChecksum,
    # GPU frame images (SPAWN.INI [Benchmark] ShotFrames/ShotViews, code/viewdiag.cpp). -Shots uses a default
    # frame list; -ShotFrames "60,300,900" names the frames; -ShotViews "40:60,80:90" gives each shot a fixed view
    # centre cell (omit it to keep the game's own view). The images land in results\<Label>_shots.
    [switch]$Shots,
    [string]$ShotFrames = '',
    [string]$ShotViews = '',
    # -ScrollPath moves the camera along a fixed path every frame (SPAWN.INI [Benchmark] ScrollPath, ScrollSpeed).
    [switch]$ScrollPath,
    [int]$ScrollSpeed = 6,
    [switch]$Fullscreen,
    [int]$Renderer = -1,        # SUN.INI [Video] Renderer for this run: 0 auto, 1 Direct3D 11, 2 Direct3D 12, 3 Vulkan, 4 OpenGL; -1 keeps the install's
    [int]$RenderWidth = 0,      # SUN.INI [Video] ScreenWidth/ScreenHeight for this run; 0 keeps the install's
    [int]$RenderHeight = 0,
    [string]$IniSet = '',       # extra scratch SUN.INI lines: "Key=value,Key2=value2", or "Section/Key=value"
    [string]$BenchExtra = '',  # extra SPAWN.INI [Benchmark] lines: "Key=value,Key2=value2" (for example ForceSelect=yes,ForceDamage=yes,Zoom=2)
    [string]$WeatherIni = '',  # lines for the scratch scenario's [Weather] section: "StartHour=1,DayLength=240" (the map's own [Weather] section is replaced)
    [string]$StructFile = '',  # a text file of [Structures] lines ("500=GDI,GAWEAP,256,x,y,0,None,1,0,1,0,0,None,None,None,0,0") added to the scratch scenario
    [string]$Bases = '',       # "no" writes Bases=no (no starting bases) into the scratch SPAWN.INI
    [string]$Credits = '',     # credits for every house (scratch SPAWN.INI)
    [string]$UnitCount = '',   # starting units per house (scratch SPAWN.INI)
    [string]$ShortGame = '',   # "no" writes ShortGame=no (a house with any unit is still alive)
    [string]$FogOfWar = '',    # "yes" enables FogOfWar=yes in scratch SPAWN.INI (default "no")
    [string]$SettingsExtra = '', # extra SPAWN.INI [Settings] lines: "Crates=yes,IonStorms=yes"
    [switch]$Player,           # the local house plays instead of observing: build queues, power-off and repair icons are the player's
    [string]$CampaignScenario = '', # e.g. GDI1A.MAP, NOD1A.MAP, FSGDI01.MAP, FSNOD01.MAP (launches single-player campaign from MIX)
    [int]$CampaignID = -1,
    [string]$CampaignFirestorm = '' # 'yes' or 'no' (defaults to 'yes' for FS* scenarios, 'no' otherwise)
)

$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $BenchDir 'isolation.ps1')
. (Join-Path $BenchDir '..\paths.ps1')
if (-not $DataDir) { $DataDir = $SunGame }
if (-not $GameDir) { $GameDir = Join-Path $SunWork '_scratch\iso\SUN' }
Assert-IsolatedDesktop
$ResultsDir = if ($env:SUN_ISO_RESULTS) { $env:SUN_ISO_RESULTS } else { Join-Path $BenchDir 'results' }
New-Item -ItemType Directory -Force -Path $ResultsDir | Out-Null

$DataDir = (Resolve-Path $DataDir).Path.TrimEnd('\')
New-Item -ItemType Directory -Force -Path $GameDir | Out-Null
$GameDir = (Resolve-Path $GameDir).Path.TrimEnd('\')
if ($GameDir -ieq $DataDir) { throw 'GameDir is the install; a test runs from a scratch copy and never writes into the install.' }
if (-not $Exe) { $Exe = Join-Path $GameDir 'Game.exe' }
$Exe = (Resolve-Path $Exe).Path
$AudioMode = $env:SUN_ISO_AUDIO_MODE   # 'key' (the exe has Background) or 'session' (older build, per-process mute)
if ($AudioMode -ne 'key' -and $AudioMode -ne 'session') { throw 'Audio mode unknown: run this through run_isolated.ps1.' }

# The build under test and the libraries beside the install's own exe, in the scratch folder.
$RunExe = Join-Path $GameDir 'Game_bench.exe'
if ($Exe -ine $RunExe) { Copy-Item $Exe $RunExe -Force }
$exeDir = Split-Path -Parent $Exe
foreach ($d in @($exeDir, $DataDir)) {
    Get-ChildItem $d -Filter '*.dll' -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike 'Language*' -and $_.Name -notlike '* (*' } |
        ForEach-Object { if (-not (Test-Path (Join-Path $GameDir $_.Name))) { Copy-Item $_.FullName $GameDir -Force } }
}
$lang = Join-Path $exeDir 'Language.dll'
if (-not (Test-Path $lang)) { $lang = Join-Path $DataDir 'Language.dll' }
Copy-Item $lang $GameDir -Force
# The movies are linked rather than copied (1.4 GB); the link is only ever read.
foreach ($m in 'MOVIES01.MIX', 'MOVIES02.MIX', 'MOVIES03.MIX') {
    $dest = Join-Path $GameDir $m
    if (-not (Test-Path $dest) -and (Test-Path (Join-Path $DataDir $m))) {
        try { New-Item -ItemType HardLink -Path $dest -Target (Join-Path $DataDir $m) | Out-Null }
        catch { Copy-Item (Join-Path $DataDir $m) $dest -Force }
    }
}

$User = Join-Path $GameDir 'user'
New-Item -ItemType Directory -Force -Path $User | Out-Null
$SpawnIni = Join-Path $User 'SPAWN.INI'
$SpawnMap = Join-Path $User 'spawnmap.ini'

$MapSrc = ''
if (-not $CampaignScenario) {
    $MapSrc = Join-Path $DataDir "Maps\Standards\$Map"
    if (-not (Test-Path $MapSrc)) { $MapSrc = Join-Path $DataDir "Maps\Firestorm\$Map" }
    if (-not (Test-Path $MapSrc)) { throw "Map $Map not found under Maps\Standards or Maps\Firestorm" }
}

$checksum = if ($NoChecksum) { 'no' } else { 'yes' }
if ($Shots -and -not $ShotFrames) { $ShotFrames = '120,600,1200' }
$ShotDir = ''
if ($ShotFrames) {
    $ShotDir = Join-Path $ResultsDir "${Label}_shots"
    New-Item -ItemType Directory -Force -Path $ShotDir | Out-Null
    Get-ChildItem $ShotDir -Filter 'VIEWDIAG_*.BMP' -ErrorAction SilentlyContinue | Remove-Item -Force
}
$countries = @(); $colors = @(); $spawns = @()
for ($i = 2; $i -le (1 + $AIPlayers); $i++) {
    $countries += "Multi$i=$($i % 2)"
    $colors    += "Multi$i=$($i - 1)"
    $spawns    += "Multi$i=$($i - 2)"
}
$bg = if ($AudioMode -eq 'key') { 'yes' } else { 'no' }

if ($CampaignScenario) {
    $fsVal = if ($CampaignFirestorm) { $CampaignFirestorm } elseif ($CampaignScenario -match '^(?i)FS') { 'yes' } else { 'no' }
    $spawn = @"
[Settings]
IsSinglePlayer=yes
Scenario=$CampaignScenario
CampaignID=$CampaignID
GameSpeed=0
Seed=$Seed
Firestorm=$fsVal
DifficultyModeHuman=1
DifficultyModeComputer=1
SkipScoreScreen=yes
AutoSaveGame=0

[Benchmark]
BenchmarkFrames=$Frames
FrameChecksum=$checksum
Background=$bg
ShotFrames=$ShotFrames
ShotViews=$ShotViews
ShotDir=$ShotDir
ScrollPath=$(if ($ScrollPath) { "yes" } else { "no" })
ScrollSpeed=$ScrollSpeed
$(($BenchExtra -split ',' | Where-Object { $_ }) -join "`r`n")
"@
} else {
$spawn = @"
[Settings]
Name=Bench
Scenario=spawnmap.ini
UIMapName=$Map
Side=0
Color=0
GameSpeed=0
Seed=$Seed
AIPlayers=$AIPlayers
AIDifficulty=1
Bases=yes
Credits=10000
UnitCount=0
TechLevel=10
ShortGame=yes
Crates=no
FogOfWar=no
Firestorm=yes
MCVRedeploy=yes
BridgeDestroy=yes
SkipScoreScreen=yes
PlayMoviesInMultiplayer=no
AutoSaveGame=0

[IsSpectator]
Multi1=yes

[HouseCountries]
$($countries -join "`r`n")

[HouseColors]
$($colors -join "`r`n")

[SpawnLocations]
$($spawns -join "`r`n")

[Benchmark]
BenchmarkFrames=$Frames
FrameChecksum=$checksum
Background=$bg
ShotFrames=$ShotFrames
ShotViews=$ShotViews
ShotDir=$ShotDir
ScrollPath=$(if ($ScrollPath) { "yes" } else { "no" })
ScrollSpeed=$ScrollSpeed
$(($BenchExtra -split ',' | Where-Object { $_ }) -join "`r`n")
"@
}

# This run's own SUN.INI, derived from the install's (only read): windowed unless -Fullscreen, scratch only.
$sun = Get-Content (Join-Path $DataDir 'SUN.INI')
if (-not $Fullscreen) {
    $sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' -replace '^(?i)Video\.Windowed=.*$', 'Video.Windowed=yes' `
                -replace '^(?i)WindowWidth=.*$', 'WindowWidth=1280' -replace '^(?i)WindowHeight=.*$', 'WindowHeight=720'
}
if ($RenderWidth -gt 0)  { $sun = $sun -replace '^(?i)ScreenWidth=.*$', "ScreenWidth=$RenderWidth" }
if ($RenderHeight -gt 0) { $sun = $sun -replace '^(?i)ScreenHeight=.*$', "ScreenHeight=$RenderHeight" }
if ($Renderer -ge 0) {
    if ($sun -match '(?im)^Renderer=') { $sun = $sun -replace '^(?i)Renderer=.*$', "Renderer=$Renderer" }
    else { $sun = $sun -replace '^(?i)(\[Video\])\s*$', "`$1`r`nRenderer=$Renderer" }
}
if ($AudioMode -eq 'session') {
    # Belt and braces for a build without the Background key; the real mute is the process's own session.
    $sun = $sun -replace '^(?i)(SoundVolume|VoiceVolume|ScoreVolume|ChatterVolume|AmbientVolume)=.*$', '$1=0.000000'
}
foreach ($kv in ($IniSet -split ',' | Where-Object { $_ })) {
    $k, $v = $kv -split '=', 2
    if ($k -match '^(\w+)/(\w+)$') {
        $sec = $Matches[1]; $k = $Matches[2]
        $sun = @($sun)
        $at = [array]::FindIndex([string[]]$sun, [Predicate[string]]{ param($l) $l -ieq "[$sec]" })
        if ($at -lt 0) { $sun = $sun + "[$sec]" + "$k=$v" }
        else {
            $end = $sun.Count
            for ($j = $at + 1; $j -lt $sun.Count; $j++) { if ($sun[$j] -match '^\[') { $end = $j; break } }
            $hit = -1
            for ($j = $at + 1; $j -lt $end; $j++) { if ($sun[$j] -match "(?i)^$k=") { $hit = $j; break } }
            if ($hit -ge 0) { $sun[$hit] = "$k=$v" } else { $sun = @($sun[0..$at]) + "$k=$v" + @($sun[($at + 1)..($sun.Count - 1)]) }
        }
        continue
    }
    if ($sun -match "(?im)^$k=") { $sun = $sun -replace "^(?i)$k=.*$", "$k=$v" }
    else { $sun = @($sun) + "$k=$v" }
}
Set-Content -Path (Join-Path $User 'SUN.INI') -Value $sun -Encoding ASCII
if (-not $CampaignScenario) {
    $mapText = @(Get-Content $MapSrc)
    if ($WeatherIni) {
        $keep = New-Object System.Collections.ArrayList; $skip = $false
        foreach ($l in $mapText) {
            if ($l -match '^\s*\[(.+?)\]') { $skip = ($Matches[1] -ieq 'Weather') }
            if (-not $skip) { $null = $keep.Add($l) }
        }
        $mapText = @($keep) + @('', '[Weather]') + @($WeatherIni -split ',' | Where-Object { $_ })
    }
    if ($StructFile) {
        $extra = @(Get-Content $StructFile | Where-Object { $_ -match '\S' })
        $out = New-Object System.Collections.ArrayList
        foreach ($l in $mapText) { $null = $out.Add($l); if ($l -match '^\s*\[Structures\]') { foreach ($e in $extra) { $null = $out.Add($e) } } }
        $mapText = @($out)
    }
    Set-Content -Path $SpawnMap -Value $mapText -Encoding ASCII
}
if ($Bases) { $spawn = $spawn -replace '(?m)^Bases=yes', ('Bases=' + $Bases) }
if ($Credits) { $spawn = $spawn -replace '(?m)^Credits=10000', ('Credits=' + $Credits) }
if ($UnitCount) { $spawn = $spawn -replace '(?m)^UnitCount=0', ('UnitCount=' + $UnitCount) }
if ($Player) { $spawn = $spawn -replace '(?m)^Multi1=yes', 'Multi1=no' }
if ($ShortGame) { $spawn = $spawn -replace '(?m)^ShortGame=yes', ('ShortGame=' + $ShortGame) }
if ($FogOfWar) { $spawn = $spawn -replace '(?m)^FogOfWar=no', ('FogOfWar=' + $FogOfWar) }
if ($SettingsExtra) {
    $extraSet = (($SettingsExtra -split ',' | Where-Object { $_ }) -join "`r`n")
    $spawn = $spawn -replace '(?m)^AutoSaveGame=0', ("AutoSaveGame=0`r`n" + $extraSet)
}
Set-Content -Path $SpawnIni -Value $spawn -Encoding ASCII
Get-ChildItem (Join-Path $User 'Debug') -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue | Remove-Item -Force

# Discord and the registry path write forced off in the INI the game will read (tests never reach the owner's Discord; bench\README.md).
Set-DiscordOffInIni -IniPath (Join-Path $User 'SUN.INI')
$proc = $null
$start = Get-Date
$launch = @('-SPAWN', '-MULTIINSTANCE', "`"-DATADIR=$DataDir`"", "`"-USERDIR=$User`"")
$mapLabel = if ($CampaignScenario) { "campaign $CampaignScenario" } else { "map $Map" }
Write-Host "[$Label] launching $Exe -SPAWN ($Frames frames, $mapLabel, seed $Seed, checksum $checksum, audio mode $AudioMode)"
try {
    $proc = Start-Process -FilePath $RunExe -ArgumentList $launch -WorkingDirectory $GameDir -PassThru
    if (-not $proc.WaitForExit($TimeoutSec * 1000)) {
        Write-Warning "[$Label] timed out after $TimeoutSec s; stopping the game this script started."
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
        $proc.WaitForExit(10000) | Out-Null
    }
    $elapsed = (Get-Date) - $start
    Write-Host ("[$Label] exited after {0:N1} s, code {1}" -f $elapsed.TotalSeconds, $proc.ExitCode)
}
finally {
    if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
}
$GameExit = if ($proc) { $proc.ExitCode } else { 1 }

Start-Sleep -Milliseconds 500
$log = Get-ChildItem -Path $User, $GameDir -Recurse -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-5) } |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $log) { throw "[$Label] no debug log written since launch" }

$lines = Get-Content $log.FullName | Where-Object { $_ -match 'BENCH |FCRC |SIMCRC |VIEWDIAG\] (shot|saveload_|struct_stress_|light_stress_|mass_battle_|combined_arms_)|\[CAMPAIGNPROBE\]|BENCH_DONE|BENCH_ABORTED|\[Spawner\]|Game loop finished|Adding event|Video: (renderer is|requested renderer)' }
Copy-Item $log.FullName (Join-Path $ResultsDir "$Label.log") -Force
$out = Join-Path $ResultsDir "$Label.txt"

function Get-Median([double[]]$v) {
    if (-not $v -or $v.Count -eq 0) { return [double]::NaN }
    $s = @($v | Sort-Object); $n = $s.Count
    if ($n % 2) { return $s[[int][math]::Floor($n / 2)] } else { return ($s[$n / 2 - 1] + $s[$n / 2]) / 2 }
}

function Get-MaxVal([double[]]$v) {
    if (-not $v -or $v.Count -eq 0) { return [double]::NaN }
    return ($v | Measure-Object -Maximum).Maximum
}

function Get-SumVal([double[]]$v) {
    if (-not $v -or $v.Count -eq 0) { return 0.0 }
    return ($v | Measure-Object -Sum).Sum
}

$bench = @($lines | Where-Object { $_ -match 'BENCH gscreen=' })
$intFields = 'gscreen', 'tactical', 'objects', 'blit', 'shroud', 'findpath', 'ai', 'upload', 'submit', 'cupload_kb'
$floatFields = 'framems', 'p99ms', 'gpu', 'relightms'
$summary = [ordered]@{ label = $Label; bench_lines = $bench.Count }
foreach ($k in $intFields) {
    $vals = @(foreach ($b in $bench) { if ($b -match "\b$k=(\d+)") { [double]$Matches[1] } })
    $summary["median_$k"] = Get-Median $vals
}
foreach ($k in $floatFields) {
    $vals = @(foreach ($b in $bench) { if ($b -match "\b$k=([\d.]+)") { [double]$Matches[1] } })
    $summary["median_$k"] = Get-Median $vals
    if ($k -eq 'p99ms' -or $k -eq 'relightms') {
        $summary["max_$k"] = Get-MaxVal $vals
    }
}
$vmemVals = @(foreach ($b in $bench) { if ($b -match '\bvmem=(\d+)MB') { [double]$Matches[1] } })
$summary['max_vmem_mb'] = Get-MaxVal $vmemVals
$cfullVals = @(foreach ($b in $bench) { if ($b -match '\bcfull=(\d+)') { [double]$Matches[1] } })
$summary['total_cfull'] = [int](Get-SumVal $cfullVals)

$done = $lines | Where-Object { $_ -match 'BENCH_DONE' } | Select-Object -Last 1
$summary.avgfps = if ($done -match 'avgfps=([\d.]+)') { [double]$Matches[1] } else { [double]::NaN }
$summary.simcrc_lines = @($lines | Where-Object { $_ -match 'SIMCRC ' }).Count
$summary.fcrc_lines = @($lines | Where-Object { $_ -match 'FCRC ' }).Count
$summary.shot_images = if ($ShotDir) { @(Get-ChildItem $ShotDir -Filter 'VIEWDIAG_*.BMP' -ErrorAction SilentlyContinue).Count } else { 0 }
$summary.shot_dir = $ShotDir
$summary.completed = [bool]$done
$summary.result_file = $out

$fmt = { param($x) if ([double]::IsNaN($x)) { 'n/a' } else { '{0:0.##}' -f $x } }
$summaryLine = ("BENCH_SUMMARY avgfps={0} framems={1} p99ms={2} max_p99ms={3} gpu={4} vmem_mb={5} findpath={6} ai={7} relightms={8} cupload_kb={9} cfull={10}" -f
    (& $fmt $summary.avgfps), (& $fmt $summary.median_framems), (& $fmt $summary.median_p99ms), (& $fmt $summary.max_p99ms),
    (& $fmt $summary.median_gpu), (& $fmt $summary.max_vmem_mb), (& $fmt $summary.median_findpath), (& $fmt $summary.median_ai),
    (& $fmt $summary.max_relightms), (& $fmt $summary.median_cupload_kb), $summary.total_cfull)

@("# label=$Label exe=$Exe frames=$Frames map=$Map seed=$Seed checksum=$checksum log=$($log.Name)") + $lines + @($summaryLine) |
    Set-Content -Path $out -Encoding ASCII

[pscustomobject]$summary | Format-List
if (-not $done) { Write-Warning "[$Label] BENCH_DONE not found: run did not complete cleanly." }

exit $GameExit
