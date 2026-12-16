<#
  Capture run of the HUD wheels (lane wheel-3201): a short skirmish with the local house playing, in which the engine's
  [Benchmark] WheelDemo=<script>:<frame> drives a wheel through the functions the mouse and the bar use (hud.cpp
  Hud_Wheel_Demo) while ShotFrames takes pictures of the whole frame. The debug log shows the [WHEEL], [TAUNT] and
  [BEACON] lines of the picks.

  Never start this directly. It starts the game, so it refuses to run anywhere but the private desktop that
  modernization\bench\run_isolated.ps1 makes:

    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind script
        -Script <this file> -Exe <Game.exe> -Label wheel_taunt_gdi -TimeoutSec 240
        -Script2 taunt -Side 0 -Width 1920 -Height 1080 -DemoFrame 60 -ShotFrames 58,64

  Everything happens in a scratch folder under <WORK>\_scratch (never the install, which is only read through
  -DATADIR). The staged taunt table with the wedge tags (<DIST>\_build\wave-3200\wheel-3201\Taunts\TAUNTS.INI) is
  put into the scratch user folder as a loose file, which wins over the archive. Pictures (BMP from the engine, PNG
  copies) and the debug log go to -OutDir\<Label>.
#>
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$Label,
    [int]$TimeoutSec = 240,
    [string]$Script2 = 'taunt',            # the WheelDemo script: taunt, taunt-cool, chat, give, pool, beacon, beacon-corner, beacon-label; +n adds power cards (taunt+3)
    [int]$Side = 0,                        # 0 GDI, 1 Nod
    [int]$Width = 1920,
    [int]$Height = 1080,
    [int]$DemoFrame = 60,
    [string]$ShotFrames = '58',            # a picture is taken six frames after the one named (ShotLag)
    [int]$Frames = 0,                      # 0: DemoFrame + 60
    [string]$Map = 'terrace.map',
    [string]$BenchExtra = 'RevealAll=yes',  # extra [Benchmark] lines: "Key=value,Key2=value2"
    [string]$Allies = '0',                 # computer players allied with the player and each other, besides the enemy
    [string]$SharedCredits = 'no',         # the match rule "Shared credits" (teamfunds.h)
    [string]$GameDir = '',
    [string]$DataDir = '',
    [string]$OutDir = ''
)

$ErrorActionPreference = 'Stop'
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Dev = if ($env:SUN_DEV_DIR) { $env:SUN_DEV_DIR } else { 'F:\SUN-DEV' }
$BenchDir = Join-Path $Dev 'modernization\bench'
. (Join-Path $BenchDir 'isolation.ps1')
. (Join-Path $BenchDir '..\paths.ps1')
Assert-IsolatedDesktop

if (-not $DataDir) { $DataDir = $SunGame }
if (-not $GameDir) { $GameDir = Join-Path $SunWork '_scratch\wheel-3201\SUN' }
if (-not $OutDir) { $OutDir = Join-Path $SunMod 'docs\_triage\shots-fixes-3200\wheel-3201' }
if ($Frames -le 0) { $Frames = $DemoFrame + 60 }
$AudioMode = $env:SUN_ISO_AUDIO_MODE
if ($AudioMode -ne 'key' -and $AudioMode -ne 'session') { throw 'Audio mode unknown: run this through run_isolated.ps1.' }

$DataDir = (Resolve-Path $DataDir).Path.TrimEnd('\')
New-Item -ItemType Directory -Force -Path $GameDir | Out-Null
$GameDir = (Resolve-Path $GameDir).Path.TrimEnd('\')
if ($GameDir -ieq $DataDir) { throw 'GameDir is the install; a test runs from a scratch copy and never writes into the install.' }
$ShotDir = Join-Path $OutDir $Label
New-Item -ItemType Directory -Force -Path $ShotDir | Out-Null
Get-ChildItem $ShotDir -Filter 'VIEWDIAG_*.*' -ErrorAction SilentlyContinue | Remove-Item -Force

# The build and the libraries beside it, in the scratch folder.
$Exe = (Resolve-Path $Exe).Path
$RunExe = Join-Path $GameDir 'Game_wheel.exe'
Copy-Item $Exe $RunExe -Force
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

$User = Join-Path $GameDir 'user'
New-Item -ItemType Directory -Force -Path $User | Out-Null

# The staged taunt table (with the wedge tags), loose in the scratch user folder.
$Staged = Join-Path $SunDist '_build\wave-3200\wheel-3201\Taunts\TAUNTS.INI'
if (Test-Path $Staged) {
    New-Item -ItemType Directory -Force -Path (Join-Path $User 'Taunts') | Out-Null
    Copy-Item $Staged (Join-Path $User 'Taunts\TAUNTS.INI') -Force
    New-Item -ItemType Directory -Force -Path (Join-Path $GameDir 'Taunts') | Out-Null
    Copy-Item $Staged (Join-Path $GameDir 'Taunts\TAUNTS.INI') -Force
} else {
    Write-Warning "[$Label] staged taunt table not found ($Staged); the wedges show the first words of each line"
}

$MapSrc = Join-Path $DataDir "Maps\Standards\$Map"
if (-not (Test-Path $MapSrc)) { $MapSrc = Join-Path $DataDir "Maps\Firestorm\$Map" }
if (-not (Test-Path $MapSrc)) { throw "Map $Map not found under Maps\Standards or Maps\Firestorm" }
Copy-Item $MapSrc (Join-Path $User 'spawnmap.ini') -Force

$bg = if ($AudioMode -eq 'key') { 'yes' } else { 'no' }
$enemy = 1 - $Side
# Seats by color: the player, the allies, then the enemy. An alliance names the other seats, counted from 0.
$allyCount = [int]$Allies
$last = $allyCount + 2
$ordinals = 'One', 'Two', 'Three', 'Four', 'Five', 'Six', 'Seven', 'Eight'
$countries = @(); $colors = @(); $spots = @(); $pacts = @()
for ($seat = 2; $seat -le $last; $seat++) {
    $countries += "Multi$seat=$(if ($seat -eq $last) { $enemy } else { $Side })"
    $colors += "Multi$seat=$($seat - 1)"
    $spots += "Multi$seat=$($seat - 1)"
}
for ($seat = 1; $allyCount -gt 0 -and $seat -lt $last; $seat++) {
    $pacts += "", "[Multi${seat}_Alliances]"
    $slot = 0
    for ($other = 1; $other -lt $last; $other++) {
        if ($other -ne $seat) { $pacts += "HouseAlly$($ordinals[$slot])=$($other - 1)"; $slot++ }
    }
}
$nl = "`r`n"
$spawn = @"
[Settings]
Name=Wheel
Scenario=spawnmap.ini
UIMapName=$Map
Side=$Side
Color=0
GameSpeed=0
Seed=12345
AIPlayers=$($allyCount + 1)
SharedCredits=$SharedCredits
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

[HouseCountries]
$($countries -join $nl)

[HouseColors]
$($colors -join $nl)

[SpawnLocations]
$($spots -join $nl)
$($pacts -join $nl)

[Benchmark]
BenchmarkFrames=$Frames
FrameChecksum=no
Background=$bg
ShotFrames=$ShotFrames
ShotDir=$ShotDir
ShotFull=yes
WheelDemo=${Script2}:$DemoFrame
$(($BenchExtra -split ',' | Where-Object { $_ }) -join "`r`n")
"@
Set-Content -Path (Join-Path $User 'SPAWN.INI') -Value $spawn -Encoding ASCII

# This run's own SUN.INI, derived from the install's (only read): windowed at the asked size.
$sun = Get-Content (Join-Path $DataDir 'SUN.INI')
$sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' -replace '^(?i)Video\.Windowed=.*$', 'Video.Windowed=yes' `
            -replace '^(?i)ScreenWidth=.*$', "ScreenWidth=$Width" -replace '^(?i)ScreenHeight=.*$', "ScreenHeight=$Height" `
            -replace '^(?i)WindowWidth=.*$', "WindowWidth=$Width" -replace '^(?i)WindowHeight=.*$', "WindowHeight=$Height"
if ($AudioMode -eq 'session') {
    $sun = $sun -replace '^(?i)(SoundVolume|VoiceVolume|ScoreVolume|ChatterVolume|AmbientVolume)=.*$', '$1=0.000000'
}
Set-Content -Path (Join-Path $User 'SUN.INI') -Value $sun -Encoding ASCII
Get-ChildItem (Join-Path $User 'Debug') -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue | Remove-Item -Force

# Discord and the registry path write forced off in the INI the game will read (tests never reach the owner's Discord).
Set-DiscordOffInIni -IniPath (Join-Path $User 'SUN.INI')

$proc = $null
$start = Get-Date
$launch = @('-SPAWN', '-MULTIINSTANCE', "`"-DATADIR=$DataDir`"", "`"-USERDIR=$User`"")
Write-Host "[$Label] launching $Script2 side $Side at ${Width}x$Height, demo from frame $DemoFrame, shots $ShotFrames, $Frames frames"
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

Start-Sleep -Milliseconds 500
$log = Get-ChildItem -Path $User, $GameDir -Recurse -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-5) } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($log) {
    Copy-Item $log.FullName (Join-Path $ShotDir 'debug.log') -Force
    Get-Content $log.FullName | Where-Object { $_ -match '\[(WHEEL|WHEELDEMO|TAUNT|BEACON|GIFT|POOL)\]|VIEWDIAG\] shot' } | Set-Content (Join-Path $ShotDir 'wheel_lines.txt') -Encoding ASCII
    Write-Host "[$Label] log lines: $(Join-Path $ShotDir 'wheel_lines.txt')"
} else {
    Write-Warning "[$Label] no debug log"
}
exit $(if ($proc) { $proc.ExitCode } else { 1 })
