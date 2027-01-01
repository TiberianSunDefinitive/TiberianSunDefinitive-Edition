<#
  Runs a fixed-seed spectator match with the GPU world view on and the frame profiler (code/frameprof.h)
  enabled, from a scratch copy of the install. Nothing in the install is read for writing: SPAWN.INI,
  spawnmap.ini and SUN.INI are taken from / written into -GameDir only.

  Prepare -GameDir once: copy the install (minus cutscenes, Reference and the repo folders), then put the
  profiling Game.exe and Language.dll from <worktree>\RunOut in it. The copy keeps its own Debug folder.

  It starts the game, so it runs only through the private desktop of run_isolated.ps1 (it refuses anywhere else):
    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind script
      -Script <worktree>\tools\profile\run_frameprof.ps1 -Exe <GameDir>\Game.exe -Label <name> -GameDir <GameDir> ...
  The system audio endpoint is never touched: a build with the [Benchmark] Background key (written into SPAWN.INI
  here) opens no audio device; for an older build run_isolated.ps1 mutes only this run's own audio sessions and the
  scratch SUN.INI volumes are set to 0. It never waits on or stops a process it did not start.

  Output: <OutDir>\<Label>_frameprof.txt (copy of Debug\FRAMEPROF.TXT), <Label>_cores.csv (per logical core
  load, game process load, GPU utilisation once a second) and <Label>_debuglog.txt (BENCH lines).
#>
param(
    [string]$GameDir = '',
    [string]$OutDir = '',      # default: <DEV>\modernization\bench\results
    [string]$Label = ('frameprof_' + (Get-Date -Format 'yyyyMMdd_HHmmss')),
    [int]$Frames = 3000,
    [string]$Map = 'sup_bh_r.map',
    [int]$Seed = 12345,
    [int]$AIPlayers = 7,
    [int]$TimeoutSec = 1500,
    [string]$Exe = ''      # run_isolated.ps1 passes it; it must be <GameDir>\Game.exe, the build that runs
)

$ErrorActionPreference = 'Stop'
$ModDir = $null
if ($env:SUN_DEV_DIR -and (Test-Path -LiteralPath (Join-Path $env:SUN_DEV_DIR 'modernization\paths.ps1'))) { $ModDir = Join-Path $env:SUN_DEV_DIR 'modernization' }
if (-not $ModDir) {
    foreach ($up in '..\..\..\modernization', '..\..\..\..\modernization') {
        $c = Join-Path $PSScriptRoot $up
        if (Test-Path -LiteralPath (Join-Path $c 'paths.ps1')) { $ModDir = (Resolve-Path $c).Path; break }
    }
}
if (-not $ModDir) { throw 'Cannot find modernization\paths.ps1; set SUN_DEV_DIR.' }
. (Join-Path $ModDir 'paths.ps1')
if (-not $OutDir) { $OutDir = Join-Path $ModDir 'bench\results' }
. (Join-Path $ModDir 'bench\isolation.ps1')
Assert-IsolatedDesktop
$AudioMode = $env:SUN_ISO_AUDIO_MODE
if ($AudioMode -ne 'key' -and $AudioMode -ne 'session') { throw 'Audio mode unknown: run this through run_isolated.ps1.' }
$Install = $SunGame
if (-not $GameDir) { throw 'Pass -GameDir <scratch copy of game install>.' }
if ((Resolve-Path $GameDir).Path.TrimEnd('\') -ieq $Install) { throw 'GameDir must not be the install.' }
if ($Exe -and ((Resolve-Path $Exe).Path -ine (Join-Path (Resolve-Path $GameDir).Path 'Game.exe'))) { throw '-Exe must be <GameDir>\Game.exe, the build that runs.' }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

if ($AudioMode -eq 'session') {
    $sunIni = Join-Path $GameDir 'SUN.INI'
    (Get-Content $sunIni) -replace '^(?i)(SoundVolume|VoiceVolume|ScoreVolume|ChatterVolume|AmbientVolume)=.*$', '$1=0.000000' |
        Set-Content -Path $sunIni -Encoding ASCII
}

$MapSrc = Join-Path $Install "Maps\Standards\$Map"
if (-not (Test-Path $MapSrc)) { $MapSrc = Join-Path $Install "Maps\Firestorm\$Map" }
if (-not (Test-Path $MapSrc)) { throw "Map $Map not found" }
Copy-Item $MapSrc (Join-Path $GameDir 'spawnmap.ini') -Force

$countries = @(); $colors = @(); $spawns = @()
for ($i = 2; $i -le (1 + $AIPlayers); $i++) {
    $countries += "Multi$i=$($i % 2)"
    $colors    += "Multi$i=$($i - 1)"
    $spawns    += "Multi$i=$($i - 2)"
}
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
FrameChecksum=no
Background=$(if ($AudioMode -eq 'key') { 'yes' } else { 'no' })
"@
Set-Content -Path (Join-Path $GameDir 'SPAWN.INI') -Value $spawn -Encoding ASCII
Remove-Item (Join-Path $GameDir 'Debug\FRAMEPROF.TXT') -Force -ErrorAction SilentlyContinue

# Discord and the registry path write forced off in the INI the game will read (tests never reach the owner's Discord; bench\README.md).
Set-DiscordOffInIni -IniPath (Join-Path $GameDir 'SUN.INI')
$proc = $null
$sampler = $null
$start = Get-Date
try {
    $start = Get-Date
    $proc = Start-Process -FilePath (Join-Path $GameDir 'Game.exe') -ArgumentList '-SPAWN' -WorkingDirectory $GameDir -PassThru
    Write-Host "[$Label] launched pid $($proc.Id): $Frames frames, map $Map, seed $Seed, $AIPlayers AI + spectator"

    $coresCsv = Join-Path $OutDir "${Label}_cores.csv"
    $nv = Get-Command nvidia-smi -ErrorAction SilentlyContinue
    $gpuCsv = Join-Path $OutDir "${Label}_gpu.csv"
    $nvProc = $null
    if ($nv) {
        $nvProc = Start-Process -FilePath $nv.Source -ArgumentList '--query-gpu=timestamp,utilization.gpu,utilization.memory,clocks.gr,power.draw --format=csv -l 1' `
            -RedirectStandardOutput $gpuCsv -NoNewWindow -PassThru
    }
    $names = $null
    $lines = New-Object System.Collections.Generic.List[string]
    $deadline = $start.AddSeconds($TimeoutSec)
    while (-not $proc.HasExited -and (Get-Date) -lt $deadline) {
        $c = Get-Counter '\Processor Information(*)\% Processor Time', "\Process(Game)\% Processor Time" -ErrorAction SilentlyContinue
        if ($c) {
            $core = @($c.CounterSamples | Where-Object { $_.Path -match 'processor information\(\d+,\d+\)' } | Sort-Object { [int](($_.InstanceName -split ',')[1]) })
            $g = $c.CounterSamples | Where-Object { $_.Path -match '\\process\(game\)' } | Select-Object -First 1
            if (-not $names) { $names = ('t,game_pct,' + (($core | ForEach-Object { 'cpu' + (($_.InstanceName -split ',')[1]) }) -join ',')); $lines.Add($names) }
            $gv = if ($g) { [math]::Round($g.CookedValue, 1) } else { '' }
            $lines.Add(('{0:N0},{1},{2}' -f ((Get-Date) - $start).TotalSeconds, $gv, (($core | ForEach-Object { [math]::Round($_.CookedValue, 0) }) -join ',')))
        }
    }
    if (-not $proc.HasExited) {
        Write-Warning "[$Label] timed out after $TimeoutSec s; closing the process this script started."
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    }
    $proc.WaitForExit(10000) | Out-Null
    $lines | Set-Content -Path $coresCsv -Encoding ASCII
    if ($nvProc -and -not $nvProc.HasExited) { Stop-Process -Id $nvProc.Id -Force -ErrorAction SilentlyContinue }
    Write-Host ("[$Label] exited after {0:N1} s, code {1}" -f ((Get-Date) - $start).TotalSeconds, $proc.ExitCode)
}
finally {
    if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
    Remove-Item (Join-Path $GameDir 'SPAWN.INI'), (Join-Path $GameDir 'spawnmap.ini') -Force -ErrorAction SilentlyContinue
}

Start-Sleep -Milliseconds 500
$prof = Join-Path $GameDir 'Debug\FRAMEPROF.TXT'
if (Test-Path $prof) { Copy-Item $prof (Join-Path $OutDir "${Label}_frameprof.txt") -Force } else { Write-Warning "[$Label] no FRAMEPROF.TXT written" }
$log = Get-ChildItem (Join-Path $GameDir 'Debug') -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-5) } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($log) {
    Get-Content $log.FullName | Where-Object { $_ -match 'BENCH|\[Spawner\]|GpuTerrain|world view|Game loop finished|Renderer|renderer|Visual' } |
        Set-Content -Path (Join-Path $OutDir "${Label}_debuglog.txt") -Encoding ASCII
}
