<#
  Plays one prepared computer match. aimatch.py writes the run folder and starts this script through
  modernization\bench\run_isolated.ps1 -Kind script, which runs it on a private desktop; it refuses to run anywhere else.

  -GameDir is the run folder (never the install). aimatch.py has written <GameDir>\user\SPAWN.INI and, for a skirmish,
  <GameDir>\user\spawnmap.ini. This script copies the exe and its libraries in, derives the run's SUN.INI from
  -DataDir's (only read), forces the Discord keys off in it, launches the game with -SPAWN -DATADIR -USERDIR, waits for
  it to end on its own (SPAWN.INI [Benchmark] BenchmarkFrames) and copies the debug log to <results>\<Label>.log,
  the frame profile to <results>\<Label>_frameprof.txt and the checksum, decision and bench lines to <results>\<Label>.txt.
  It exits with the game's exit code.
#>
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$GameDir,
    [Parameter(Mandatory = $true)][string]$DataDir,
    [Parameter(Mandatory = $true)][string]$Label,
    [int]$TimeoutSec = 1500,
    [int]$RenderWidth = 1280,
    [int]$RenderHeight = 720,
    [string]$IniSet = ''        # extra lines for the run's SUN.INI: "Section/Key=value;Key=value"
)

$ErrorActionPreference = 'Stop'
$ModDir = $null
foreach ($up in @($env:SUN_DEV_DIR, (Join-Path $PSScriptRoot '..\..\..\..'), (Join-Path $PSScriptRoot '..\..\..'))) {
    if ($up -and (Test-Path -LiteralPath (Join-Path $up 'modernization\paths.ps1'))) { $ModDir = (Resolve-Path (Join-Path $up 'modernization')).Path; break }
}
if (-not $ModDir) { throw 'modernization\paths.ps1 not found above this script; set SUN_DEV_DIR.' }
. (Join-Path $ModDir 'paths.ps1')
. (Join-Path $ModDir 'bench\isolation.ps1')
Assert-IsolatedDesktop
$ResultsDir = if ($env:SUN_ISO_RESULTS) { $env:SUN_ISO_RESULTS } else { throw 'Run this through run_isolated.ps1.' }
$AudioMode = $env:SUN_ISO_AUDIO_MODE
if ($AudioMode -ne 'key' -and $AudioMode -ne 'session') { throw 'Audio mode unknown: run this through run_isolated.ps1.' }

$DataDir = (Resolve-Path $DataDir).Path.TrimEnd('\')
$GameDir = (Resolve-Path $GameDir).Path.TrimEnd('\')
if ($GameDir -ieq $DataDir -or $GameDir -ieq $SunGame.TrimEnd('\')) { throw 'GameDir is an install; a test runs from a scratch copy.' }
$Exe = (Resolve-Path $Exe).Path
$User = Join-Path $GameDir 'user'
$SpawnIni = Join-Path $User 'SPAWN.INI'
if (-not (Test-Path $SpawnIni)) { throw "No SPAWN.INI in ${User}: aimatch.py prepares the run folder." }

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
foreach ($m in 'MOVIES01.MIX', 'MOVIES02.MIX', 'MOVIES03.MIX') {
    $dest = Join-Path $GameDir $m
    if (-not (Test-Path $dest) -and (Test-Path (Join-Path $DataDir $m))) {
        try { New-Item -ItemType HardLink -Path $dest -Target (Join-Path $DataDir $m) | Out-Null }
        catch { Copy-Item (Join-Path $DataDir $m) $dest -Force }
    }
}

# The run's own SUN.INI, derived from the data folder's: windowed, the asked render size.
$sun = @(Get-Content (Join-Path $DataDir 'SUN.INI'))
$sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' -replace '^(?i)Video\.Windowed=.*$', 'Video.Windowed=yes' `
            -replace '^(?i)WindowWidth=.*$', 'WindowWidth=1280' -replace '^(?i)WindowHeight=.*$', 'WindowHeight=720'
if ($RenderWidth -gt 0)  { $sun = $sun -replace '^(?i)ScreenWidth=.*$', "ScreenWidth=$RenderWidth" }
if ($RenderHeight -gt 0) { $sun = $sun -replace '^(?i)ScreenHeight=.*$', "ScreenHeight=$RenderHeight" }
if ($AudioMode -eq 'session') {
    $sun = $sun -replace '^(?i)(SoundVolume|VoiceVolume|ScoreVolume|ChatterVolume|AmbientVolume)=.*$', '$1=0.000000'
}
foreach ($kv in ($IniSet -split ';' | Where-Object { $_ })) {
    $k, $v = $kv -split '=', 2
    $sec = ''
    if ($k -match '^(\w+)/(\w+)$') { $sec = $Matches[1]; $k = $Matches[2] }
    if ($k -match '(?i)^(DiscordStatus|DiscordInvites|WritePathToRegistry)$') { throw "IniSet may not set $k." }
    if (-not $sec) {
        if ($sun -match "(?im)^$k=") { $sun = $sun -replace "^(?i)$k=.*$", "$k=$v" } else { $sun = @($sun) + "$k=$v" }
        continue
    }
    $at = [array]::FindIndex([string[]]$sun, [Predicate[string]]{ param($l) $l -ieq "[$sec]" })
    if ($at -lt 0) { $sun = @($sun) + "[$sec]" + "$k=$v"; continue }
    $end = $sun.Count
    for ($j = $at + 1; $j -lt $sun.Count; $j++) { if ($sun[$j] -match '^\[') { $end = $j; break } }
    $hit = -1
    for ($j = $at + 1; $j -lt $end; $j++) { if ($sun[$j] -match "(?i)^$k=") { $hit = $j; break } }
    if ($hit -ge 0) { $sun[$hit] = "$k=$v" } else { $sun = @($sun[0..$at]) + "$k=$v" + @($sun[($at + 1)..($sun.Count - 1)]) }
}
Set-Content -Path (Join-Path $User 'SUN.INI') -Value $sun -Encoding ASCII
$spawn = Get-Content $SpawnIni -Raw
$spawn = $spawn -replace '(?m)^Background=.*$', ('Background=' + $(if ($AudioMode -eq 'key') { 'yes' } else { 'no' }))
Set-Content -Path $SpawnIni -Value $spawn -Encoding ASCII -NoNewline
Get-ChildItem (Join-Path $User 'Debug') -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue | Remove-Item -Force
Remove-Item (Join-Path $GameDir 'Debug\FRAMEPROF.TXT') -Force -ErrorAction SilentlyContinue

# Discord and the registry path write forced off in the INI the game reads (after the last INI edit).
Set-DiscordOffInIni -IniPath (Join-Path $User 'SUN.INI')
$proc = $null
$start = Get-Date
$launch = @('-SPAWN', '-MULTIINSTANCE', "`"-DATADIR=$DataDir`"", "`"-USERDIR=$User`"")
Write-Host "[$Label] launching $Exe -SPAWN (audio mode $AudioMode)"
try {
    $proc = Start-Process -FilePath $RunExe -ArgumentList $launch -WorkingDirectory $GameDir -PassThru
    if (-not $proc.WaitForExit($TimeoutSec * 1000)) {
        Write-Warning "[$Label] timed out after $TimeoutSec s; stopping the game this script started."
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
        $proc.WaitForExit(10000) | Out-Null
    }
    Write-Host ("[$Label] exited after {0:N1} s, code {1}" -f ((Get-Date) - $start).TotalSeconds, $proc.ExitCode)
}
finally {
    if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
}
$GameExit = if ($proc) { $proc.ExitCode } else { 1 }

Start-Sleep -Milliseconds 500
$log = Get-ChildItem -Path $User, $GameDir -Recurse -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-5) } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $log) { Write-Warning "[$Label] no debug log written since launch"; exit $(if ($GameExit -eq 0) { 1 } else { $GameExit }) }
Copy-Item $log.FullName (Join-Path $ResultsDir "$Label.log") -Force
$prof = Join-Path $GameDir 'Debug\FRAMEPROF.TXT'
if (Test-Path $prof) { Copy-Item $prof (Join-Path $ResultsDir "${Label}_frameprof.txt") -Force }
$lines = Get-Content $log.FullName | Where-Object { $_ -match '\[AI\]|\bBENCH(_DONE|_ABORTED| gscreen)|SIMCRC |FCRC |\[BENCHPLAY\]|saveload_|\[Spawner\]|Game loop finished|^Commit |Multiplayer start' }
@("# label=$Label exe=$Exe data=$DataDir log=$($log.Name) exit=$GameExit") + $lines | Set-Content -Path (Join-Path $ResultsDir "$Label.txt") -Encoding ASCII
$done = $lines | Where-Object { $_ -match 'BENCH_DONE' } | Select-Object -Last 1
if (-not $done) { Write-Warning "[$Label] BENCH_DONE not found: the run did not complete cleanly." } else { Write-Host "[$Label] $done" }
exit $GameExit
