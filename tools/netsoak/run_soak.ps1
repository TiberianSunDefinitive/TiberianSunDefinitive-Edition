<#
  Launches two or three copies of the game against each other on this machine over loopback and
  compares what each computed.

  Each copy gets its own scratch directory: a copy of the build under test, its own SUN.INI and
  SPAWN.INI, its own debug logs and saved games. The install named by -GameDir is read for its
  data (-DATADIR) and is never written to. Nothing is copied into it and SUN.INI there is only read.

  Optional parts:
    -Loss/-Delay/-Jitter/-Reorder/-Blackout/-Cut  put tools\netsoak\relay.py between the copies
    -HostCopy N                               the copy whose SPAWN.INI says Host=yes (default 0)
    -InjectEvery N                            each copy gives an order about every N frames ([Soak] in SPAWN.INI)
    -SoakExtra 'K:Key=Value;...'              copy K leaves, votes, loads or answers a screen by itself (extra [Soak] lines)
    -WeatherTrace -VeinholeWake N            record weather and check existing gas across a wind shift (Seismic, N=530)
    -UnitCount N                              starting units per house (default 0)
    -FriendlyFire no                          writes FriendlyFire=no into every copy's SPAWN.INI (the lobby option off)
    -Allies '0-1;0-3'                         allies the seats of the pairs (seat numbers from 0: humans first, then the computers)
    -InjectFriendlyFire                       about half of the injected orders attack a unit of the player's own house or an ally
    -HeapFill CD,00,AB                        OPENTS_HEAP_FILL per copy, to flush out uninitialised state
    -Seal                                     hands each copy keys for the others, so the match's datagrams carry a seal
    -LanRoom [-LanRoomPassword X]             the copies meet in the local network lobby first and start from its room
    -EpicRoom [-EpicDir X]                    the copies meet and play through the Epic relay helper, over a simulated Epic
                                              network (epichub.py); -Loss, -Delay, -Jitter, -Reorder, -Blackout and -Cut act on that
    -EpicRoom -EpicLobby                      the copies meet in the lobby at the simulated Epic
    -LanRoomMode DeathMatch                   the mode the room of -LanRoom or -EpicRoom is set to (default the standard game)
    -DropInstance K -DropAfterSec S           stops copy K (one this script started) S seconds in

  This script starts games, so it runs only through the private desktop of
  <DEV>\modernization\bench\run_isolated.ps1 (it refuses anywhere else): the copies and the
  relay start on that desktop, take none of the owner's input and cannot cover the owner's screen. It never
  touches the system audio endpoint. A build with the [Benchmark] Background key (written into each copy's
  SPAWN.INI) opens no audio device; for an older build run_isolated.ps1 mutes only the audio sessions of this
  run's own processes. Nothing waits on or stops a process this script did not start; the copies run from
  scratch folders, so a Game.exe the owner is playing from the install does not matter. Loopback only: no
  outside server and no CnCNet.

  Example:
    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind soak -SoakScript tools\netsoak\run_soak.ps1 -Exe <DEV>\_worktrees\<name>\RunOut\Game.exe -Instances 3 -Frames 6000 -Loss 20 -Reorder 10 -InjectEvery 90 -Label loss20

  -DryRun builds the scratch directories and prints the commands without launching anything (it may run
  outside the private desktop).
#>
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [ValidateRange(2, 16)][int]$Instances = 2,
    [string]$GameDir = '',       # the install, read only (default: the game folder of modernization\paths.json)
    [string]$WorkRoot = (Join-Path $env:TEMP 'opents-soak'),
    [string]$Label = ('soak_' + (Get-Date -Format 'yyyyMMdd_HHmmss')),
    [int]$Frames = 6000,
    [string]$Map = 'terrace.map',
    [int]$Seed = 12345,
    [int]$AIPlayers = 2,
    [int]$GameSpeed = 0,
    [double]$Loss = 0,
    [double]$Delay = 0,
    [double]$Jitter = 0,
    [double]$Reorder = 0,
    [string]$Blackout = '',
    [string]$Cut = '',
    [int]$HostCopy = 0,             # the copy whose SPAWN.INI says Host=yes
    [int]$InjectEvery = 0,
    [int]$UnitCount = 0,            # starting units per house (SPAWN.INI UnitCount)
    [string]$FriendlyFire = '',     # 'no' writes FriendlyFire=no into SPAWN.INI [Settings]; empty keeps the default (on)
    [string]$Allies = '',           # 'A-B;C-D': seat pairs allied from the start (SPAWN.INI [MultiN_Alliances])
    [switch]$InjectFriendlyFire,    # [Soak] InjectFriendlyFire=yes: orders that attack the player's own or allied units
    [string[]]$HeapFill = @(),
    [switch]$Seal,                  # hands each copy keys for the others, so the match's datagrams carry a seal
    [switch]$LanRoom,               # copy 0 hosts a room in the local network lobby, the others join it, and the room starts the match
    [string]$LanRoomPassword = '',
    [string]$LanRoomMode = '',      # a mode's ID; more than eight copies need one that seats them
    [switch]$EpicRoom,              # like -LanRoom, through the Epic relay helper and a simulated Epic network
    [switch]$EpicLobby,             # with -EpicRoom: the copies meet through the lobby at the simulated Epic
    [string]$EpicDir = '',          # tools\epicrelay's build folder: Release\epicrelay.exe and simulator\Release\EOSSDK-Win64-Shipping.dll
    [int]$EpicSignInSec = 0,        # the simulated sign-in lasts this long; 0 keeps it good for the whole run
    [int]$DropInstance = -1,
    [int]$DropAfterSec = 60,
    [int]$ReconnectTicks = 900,
    [int]$TimeoutSec = 3600,
    [int]$BasePort = 43100,
    [string]$IsolationLib = '',   # default: <DEV>\modernization\bench\isolation.ps1
    [int]$Renderer = -1,        # SUN.INI [Video] Renderer for the copies: 0 auto, 1 Direct3D 11, 2 Direct3D 12; -1 keeps the install's
    [int]$RenderWidth = 0,      # SUN.INI [Video] ScreenWidth/ScreenHeight for the copies; 0 keeps the install's
    [int]$RenderHeight = 0,
    [int]$WindowWidth = 960,    # the copies' window size
    [int]$WindowHeight = 540,
    [string]$SettingsExtra = '',  # extra SPAWN.INI [Settings] lines: "UIGameMode=SoleSurvivor,Crates=yes"
    [string]$NetcodeMode = '',    # optional: 'Lockstep' or 'HybridRollback' (written into [Settings] when non-empty)
    [switch]$InjectRich,          # [Soak] InjectRich=yes (when supported by build)
    [switch]$RequireRollbacks,    # pass --require-rollbacks to compare_fcrc.py when supported
    [string]$MassBattle = '',     # optional [Benchmark] MassBattle=PER:CX:CY:RAD:FRAME
    [string]$BenchExtra = '',     # extra comma-separated [Benchmark] lines
    [string]$SoakExtra = '',      # extra [Soak] lines, each for one copy: '2:LeaveFrame=2000;0:DesyncAnswer=continue'
    [switch]$WeatherTrace,
    [int]$VeinholeWake = 0,
    [switch]$DryRun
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
if (-not $GameDir) { $GameDir = $SunGame }
if (-not $IsolationLib) { $IsolationLib = Join-Path $ModDir 'bench\isolation.ps1' }
. $IsolationLib
if (-not $DryRun) { Assert-IsolatedDesktop }
$AudioMode = if ($DryRun -and -not $env:SUN_ISO_AUDIO_MODE) { 'key' } else { $env:SUN_ISO_AUDIO_MODE }
if (-not $DryRun -and $AudioMode -ne 'key' -and $AudioMode -ne 'session') { throw 'Audio mode unknown: run this through run_isolated.ps1.' }
$ToolDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoDir = Split-Path -Parent (Split-Path -Parent $ToolDir)
$Exe = (Resolve-Path $Exe).Path
$ExeDir = Split-Path -Parent $Exe
$GameDir = (Resolve-Path $GameDir).Path
$Run = [System.IO.Path]::GetFullPath((Join-Path $WorkRoot $Label))
$HeapFill = @($HeapFill | ForEach-Object { $_ -split ',' })
$Started = New-Object System.Collections.ArrayList   # processes this script started, and only those

$InstallPrefix = $GameDir.TrimEnd('\') + '\'
if (($Run + '\').StartsWith($InstallPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw 'WorkRoot lies inside the install; scratch files must stay out of it.'
}

$MapSrc = Join-Path $GameDir "Maps\Standards\$Map"
if (-not (Test-Path $MapSrc)) { $MapSrc = Join-Path $GameDir "Maps\Firestorm\$Map" }
if (-not (Test-Path $MapSrc)) { throw "Map $Map not found under Maps\Standards or Maps\Firestorm" }

New-Item -ItemType Directory -Force -Path $Run | Out-Null
$relay = ($Loss -gt 0 -or $Delay -gt 0 -or $Jitter -gt 0 -or $Reorder -gt 0 -or $Blackout -ne '' -or $Cut -ne '')
$GameBase = $BasePort
$RelayBase = $BasePort + 100
$LobbyBase = $BasePort + 400
$HubPort = $BasePort + 500
if ($EpicLobby -and -not $EpicRoom) { throw '-EpicLobby goes with -EpicRoom.' }
if ($EpicRoom) {
    if ($LanRoom -or $Seal) { throw '-EpicRoom goes without -LanRoom and -Seal.' }
    $LanRoom = $true
    $EpicVariables = 'CLIENT_ID', 'CLIENT_SECRET', 'DEPLOYMENT_ID', 'ENCRYPTION_KEY', 'PRODUCT_ID', 'SANDBOX_ID' | ForEach-Object { "OPENTS_EOS_$_" }
    $EpicFiles = @('Release\epicrelay.exe', 'simulator\Release\EOSSDK-Win64-Shipping.dll' | ForEach-Object { Join-Path $EpicDir $_ })
    foreach ($f in $EpicFiles) { if (-not $EpicDir -or -not (Test-Path -LiteralPath $f)) { throw "-EpicDir: $f is missing; build tools\epicrelay first." } }
}
if ($LanRoom -and -not $EpicRoom -and ($relay -or $Seal)) { throw '-LanRoom goes with neither the relay nor -Seal: the room chooses the ports and makes the keys itself.' }
if ($LanRoom -and $Instances -gt 8 -and -not $LanRoomMode) { throw 'The standard game seats eight; name a mode for more with -LanRoomMode.' }
# Without a lobby two copies meet by a friend code. More are a group, and a folder says who belongs to it.
$EpicGroup = if ($EpicRoom -and -not $EpicLobby -and $Instances -gt 2) { Join-Path $Run 'group' } else { '' }
if ($EpicGroup) {
    New-Item -ItemType Directory -Force -Path $EpicGroup | Out-Null
    Get-ChildItem -LiteralPath $EpicGroup -File | Remove-Item -Force
}

function Get-PeerPort([int]$From, [int]$To) {
    if ($relay) { return $RelayBase + $From * 16 + $To }
    return $GameBase + $To
}

# A made-up key for the datagrams of one copy to another, the same on both sides.
function Get-SealKey([int]$From, [int]$To) {
    $bytes = [System.Text.Encoding]::ASCII.GetBytes("soak $Seed $From $To")
    return (-join ([System.Security.Cryptography.SHA256]::Create().ComputeHash($bytes) | ForEach-Object { $_.ToString('x2') }))
}

$names = @(0..15 | ForEach-Object { "Soak$_" })
$dirs = @()
for ($i = 0; $i -lt $Instances; $i++) {
    $instExe = Join-Path $Run "inst$i\exe"
    $userDir = Join-Path $Run "inst$i\user"
    New-Item -ItemType Directory -Force -Path $instExe, $userDir | Out-Null

    # The build under test, its matching Language.dll, and the support libraries beside the install's executable.
    Copy-Item $Exe (Join-Path $instExe 'Game.exe') -Force
    $langCopied = $false
    foreach ($langCand in @(
            (Join-Path $ExeDir 'Language.dll'),
            (Join-Path $ExeDir '..\..\..\RunOut\Language.dll'),
            (Join-Path $ExeDir '..\..\code\language\Release\Language.dll'),
            (Join-Path $GameDir 'Language.dll'))) {
        if (Test-Path -LiteralPath $langCand) {
            Copy-Item $langCand (Join-Path $instExe 'Language.dll') -Force
            $langCopied = $true
            break
        }
    }
    if (-not $langCopied) { throw "Language.dll not found beside $Exe or under $GameDir" }
    Get-ChildItem $GameDir -Filter '*.dll' -File | Where-Object { $_.Name -notlike 'Language*' -and $_.Name -notlike '* (*' } |
        ForEach-Object { Copy-Item $_.FullName $instExe -Force }

    # This copy's settings: the user's SUN.INI as a starting point, windowed and small. The original is only read.
    $sun = Get-Content (Join-Path $GameDir 'SUN.INI')
    $sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' -replace '^(?i)Video\.Windowed=.*$', 'Video.Windowed=yes' `
                -replace '^(?i)WindowWidth=.*$', "WindowWidth=$WindowWidth" -replace '^(?i)WindowHeight=.*$', "WindowHeight=$WindowHeight"
    if ($RenderWidth -gt 0)  { $sun = $sun -replace '^(?i)ScreenWidth=.*$', "ScreenWidth=$RenderWidth" }
    if ($RenderHeight -gt 0) { $sun = $sun -replace '^(?i)ScreenHeight=.*$', "ScreenHeight=$RenderHeight" }
    if ($Renderer -ge 0) {
        if ($sun -match '(?im)^Renderer=') { $sun = $sun -replace '^(?i)Renderer=.*$', "Renderer=$Renderer" }
        else { $sun = $sun -replace '^(?i)(\[Video\])\s*$', "`$1`r`nRenderer=$Renderer" }
    }
    if ($LanRoom) {
        # The room's host gives out the match's ports from this one on.
        if ($sun -match '(?i)^LanGamePort=') { $sun = $sun -replace '^(?i)LanGamePort=.*$', "LanGamePort=$GameBase" }
        elseif ($sun -match '(?i)^\[CnCNet\]\s*$') { $sun = $sun -replace '^(?i)(\[CnCNet\])\s*$', "`$1`r`nLanGamePort=$GameBase" }
        else { $sun = @($sun) + '[CnCNet]' + "LanGamePort=$GameBase" }
    }
    if ($AudioMode -eq 'session') {
        $sun = $sun -replace '^(?i)(SoundVolume|VoiceVolume|ScoreVolume|ChatterVolume|AmbientVolume)=.*$', '$1=0.000000'
    }
    Set-Content -Path (Join-Path $userDir 'SUN.INI') -Value $sun -Encoding ASCII
    # Discord and the registry path write forced off in the INI the game will read (tests never reach the owner's Discord; bench\README.md).
    Set-DiscordOffInIni -IniPath (Join-Path $userDir 'SUN.INI')
    if (-not $LanRoom) { Copy-Item $MapSrc (Join-Path $userDir 'spawnmap.ini') -Force }

    # Seat numbering follows the colour order the game sorts the human seats into, so colour i is seat i.
    $lines = New-Object System.Collections.ArrayList
    $null = $lines.Add('[Settings]')
    foreach ($l in @(
            "Name=$($names[$i])", "Scenario=spawnmap.ini", "UIMapName=$Map", "Side=$($i % 2)", "Color=$i",
            "Port=$($GameBase + $i)", ("Host=" + $(if ($i -eq $HostCopy) { 'yes' } else { 'no' })),
            "GameSpeed=$GameSpeed", "Seed=$Seed", "AIPlayers=$AIPlayers", 'AIDifficulty=1', 'Bases=yes', 'Credits=10000',
            "UnitCount=$UnitCount", 'TechLevel=10', 'ShortGame=yes', 'Crates=no', 'FogOfWar=no', 'Firestorm=yes', 'MCVRedeploy=yes',
            'BridgeDestroy=yes', 'SkipScoreScreen=yes', 'PlayMoviesInMultiplayer=no', 'AutoSaveGame=0',
            "ReconnectTimeout=$ReconnectTicks")) { $null = $lines.Add($l) }
    if ($FriendlyFire -ne '') { $null = $lines.Add("FriendlyFire=$FriendlyFire") }
    if ($NetcodeMode -ne '') { $null = $lines.Add("NetcodeMode=$NetcodeMode") }
    foreach ($l in ($SettingsExtra -split ',' | Where-Object { $_ })) {
        # An extra line takes the place of the script's own one for the same key.
        foreach ($own in @($lines | Where-Object { $_.StartsWith(($l -split '=')[0] + '=') })) { $lines.Remove($own) }
        $null = $lines.Add($l)
    }
    $other = 1
    for ($k = 0; $k -lt $Instances; $k++) {
        if ($k -eq $i) { continue }
        $null = $lines.Add("[Other$other]")
        foreach ($l in @("Name=$($names[$k])", "Side=$($k % 2)", "Color=$k", 'Ip=127.0.0.1', "Port=$(Get-PeerPort $i $k)")) { $null = $lines.Add($l) }
        $other++
    }
    $countries = @(); $colors = @(); $spawns = @()
    for ($s = 0; $s -lt (16 - $Instances) -and $s -lt $AIPlayers; $s++) {
        $seat = $Instances + $s + 1
        $countries += "Multi$seat=$($seat % 2)"
        $colors += "Multi$seat=$($seat - 1)"
    }
    for ($s = 1; $s -le ($Instances + $AIPlayers); $s++) { $spawns += "Multi$s=$($s - 1)" }
    $text = ($lines -join "`r`n")
    $text += "`r`n[HouseCountries]`r`n$($countries -join "`r`n")`r`n[HouseColors]`r`n$($colors -join "`r`n")`r`n[SpawnLocations]`r`n$($spawns -join "`r`n")"
    $ordinals = 'HouseAllyOne', 'HouseAllyTwo', 'HouseAllyThree', 'HouseAllyFour', 'HouseAllyFive', 'HouseAllySix', 'HouseAllySeven', 'HouseAllyEight',
        'HouseAllyNine', 'HouseAllyTen', 'HouseAllyEleven', 'HouseAllyTwelve', 'HouseAllyThirteen', 'HouseAllyFourteen', 'HouseAllyFifteen', 'HouseAllySixteen'
    $allied = @{}
    foreach ($pair in ($Allies -split ';' | Where-Object { $_.Trim() -ne '' })) {
        $ends = $pair.Trim() -split '-'
        $a = [int]$ends[0]; $b = [int]$ends[1]
        if (-not $allied.ContainsKey($a)) { $allied[$a] = New-Object System.Collections.ArrayList }
        if (-not $allied.ContainsKey($b)) { $allied[$b] = New-Object System.Collections.ArrayList }
        $null = $allied[$a].Add($b); $null = $allied[$b].Add($a)
    }
    foreach ($seat in ($allied.Keys | Sort-Object)) {
        $text += "`r`n[Multi$($seat + 1)_Alliances]"
        for ($k = 0; $k -lt $allied[$seat].Count; $k++) { $text += "`r`n$($ordinals[$k])=$($allied[$seat][$k])" }
    }
    if ($LanRoom) { $text = "[Settings]`r`nName=$($names[$i])" }   # the room writes the rest
    $text += "`r`n[Benchmark]`r`nBenchmarkFrames=$Frames`r`nFrameChecksum=yes`r`nBackground=$(if ($AudioMode -eq 'key') { 'yes' } else { 'no' })`r`n"
    if ($WeatherTrace) { $text += "WeatherTrace=yes`r`n" }
    if ($VeinholeWake -gt 0) { $text += "VeinholeWake=$VeinholeWake`r`n" }
    if ($MassBattle -ne '') { $text += "MassBattle=$MassBattle`r`n" }
    foreach ($l in ($BenchExtra -split ',' | Where-Object { $_.Trim() -ne '' })) { $text += "$($l.Trim())`r`n" }
    if ($LanRoom) {
        $ports = @($i) + @(0..($Instances - 1) | Where-Object { $_ -ne $i }) | ForEach-Object { $LobbyBase + $_ }
        $text += "LanRoom=$(if ($i -eq 0) { 'host' } else { 'join' })`r`nLanRoomSeats=$Instances`r`nLanRoomPorts=$($ports -join ',')`r`nLanRoomMap=$Map`r`n"
        if ($LanRoomPassword -ne '') { $text += "LanRoomPassword=$LanRoomPassword`r`n" }
        if ($LanRoomMode -ne '') { $text += "LanRoomMode=$LanRoomMode`r`n" }
        if ($EpicRoom) {
            $text += "LanRoomEpic=$HubPort`r`n"
            $text += if ($EpicLobby) { "LanRoomLobby=1`r`n" } elseif ($EpicGroup) { "LanRoomGroup=$EpicGroup`r`n" }
                else { "LanRoomInvite=$(Join-Path $Run 'invite.txt')`r`n" }
            $epicTo = Join-Path $instExe 'Epic'
            New-Item -ItemType Directory -Force -Path $epicTo | Out-Null
            $EpicFiles | ForEach-Object { Copy-Item -LiteralPath $_ $epicTo -Force }
        }
    }
    $text += "[Soak]`r`nInjectEvery=$InjectEvery`r`nInjectSeed=$($Seed + $i)`r`n"
    if ($InjectFriendlyFire) { $text += "InjectFriendlyFire=yes`r`n" }
    if ($InjectRich) { $text += "InjectRich=yes`r`n" }
    foreach ($l in ($SoakExtra -split ';' | Where-Object { $_.Trim() -ne '' })) {
        $copy, $line = $l.Trim() -split ':', 2
        if ([int]$copy -eq $i) { $text += "$line`r`n" }
    }
    # The room writes its launch file beside the executable, over this one; the user folder would be looked in first.
    Set-Content -Path (Join-Path $(if ($LanRoom) { $instExe } else { $userDir }) 'SPAWN.INI') -Value $text -Encoding ASCII

    $dirs += [pscustomobject]@{ Index = $i; Exe = (Join-Path $instExe 'Game.exe'); ExeDir = $instExe; User = $userDir }
}
Write-Host "[$Label] scratch directories under $Run"

# What a room leaves for the game it starts: the match's number (these launch files name none), then each other copy's
# address, the key for what goes to it and the key for what comes from it.
function Get-SealKeys([int]$From) {
    return ('1;0' + (-join (0..($Instances - 1) | Where-Object { $_ -ne $From } | ForEach-Object {
        ";127.0.0.1:$(Get-PeerPort $From $_):$(Get-SealKey $From $_):$(Get-SealKey $_ $From)" })))
}

function Start-Instance($d) {
    $heap = if ($d.Index -lt $HeapFill.Count) { $HeapFill[$d.Index] } else { '' }
    $launchArgs = @('-SPAWN', '-MULTIINSTANCE', "`"-DATADIR=$GameDir`"", "`"-USERDIR=$($d.User)`"")
    Write-Host ("[$Label] launching instance {0}: {1} {2} heapfill='{3}'" -f $d.Index, $d.Exe, ($launchArgs -join ' '), $heap)
    if ($DryRun) { return $null }
    if ($heap -ne '') { $env:OPENTS_HEAP_FILL = $heap } else { Remove-Item Env:OPENTS_HEAP_FILL -ErrorAction SilentlyContinue }
    if ($Seal) { $env:OPENTS_MATCH_KEYS = Get-SealKeys $d.Index } else { Remove-Item Env:OPENTS_MATCH_KEYS -ErrorAction SilentlyContinue }
    if ($EpicRoom) {
        # Made-up values: the simulator takes any, and Epic's own servers are never asked.
        foreach ($v in $EpicVariables) { Set-Item "Env:$v" 'fixture' }
        $env:OPENTS_SIM_EPIC = "$HubPort;$('{0:x32}' -f ($d.Index + 1))" + $(if ($EpicSignInSec -gt 0) { ";$EpicSignInSec" })
        if ($EpicLobby) {
            # A display name, and the copy before this one as a friend.
            if ($EpicSignInSec -le 0) { $env:OPENTS_SIM_EPIC += ';' }
            $env:OPENTS_SIM_EPIC += ";Tester $($d.Index + 1);$('{0:x32}' -f (($d.Index + $Instances - 1) % $Instances + 1))"
        }
    }
    try { $p = Start-Process -FilePath $d.Exe -ArgumentList $launchArgs -WorkingDirectory $d.ExeDir -PassThru }
    finally { Remove-Item Env:OPENTS_HEAP_FILL, Env:OPENTS_MATCH_KEYS -ErrorAction SilentlyContinue }
    $null = $Started.Add($p)
    return $p
}

$relayProc = $null
$procs = @{}
$start = Get-Date
try {
    if ($relay -or $EpicRoom) {
        $relayArgs = if ($EpicRoom) { @('-I', ('"' + (Join-Path $ToolDir 'epichub.py') + '"'), '--port', $HubPort) }
            else { @('-I', ('"' + (Join-Path $ToolDir 'relay.py') + '"'), '--peers', $Instances, '--listen-base', $RelayBase, '--game-base', $GameBase) }
        $relayArgs += @('--loss', $Loss, '--delay', $Delay, '--jitter', $Jitter, '--reorder', $Reorder, '--seed', $Seed,
            '--stats', ('"' + (Join-Path $Run 'relay_stats.json') + '"'))
        if ($Blackout -ne '') { $relayArgs += @('--blackout', $Blackout) }
        # -Cut 'I-J,START[,LENGTH];I-J,...': a dead route between two copies; the other routes stay up. ItoJ: only what I sends to J.
        foreach ($c in ($Cut -split ';' | Where-Object { $_.Trim() -ne '' })) { $relayArgs += @('--cut', $c.Trim()) }
        Write-Host "[$Label] relay: py $($relayArgs -join ' ')"
        if (-not $DryRun) {
            $relayProc = Start-Process -FilePath 'py' -ArgumentList $relayArgs -PassThru -WindowStyle Hidden
            $null = $Started.Add($relayProc)
            Start-Sleep -Milliseconds 800
        }
    }

    foreach ($d in $dirs) {
        $procs[$d.Index] = Start-Instance $d
        if (-not $DryRun) { Start-Sleep -Seconds 2 }
    }

    if (-not $DryRun) {
        $start = Get-Date
        $dropped = $false
        while ($true) {
            $running = @($procs.Values | Where-Object { $_ -and -not $_.HasExited })
            if ($running.Count -eq 0) {
                # The relay writes relay_stats.json about once a second and is stopped by force below, so give it time to write the last counts.
                if ($relayProc) { Start-Sleep -Milliseconds 2500 }
                break
            }
            $elapsed = ((Get-Date) - $start).TotalSeconds
            if ($DropInstance -ge 0 -and -not $dropped -and $elapsed -ge $DropAfterSec -and $procs.ContainsKey($DropInstance)) {
                $victim = $procs[$DropInstance]
                if ($victim -and -not $victim.HasExited) {
                    Write-Host ("[$Label] dropping instance $DropInstance (pid {0}) after {1:N0} s" -f $victim.Id, $elapsed)
                    Stop-Process -Id $victim.Id -Force
                }
                $dropped = $true
            }
            if ($elapsed -ge $TimeoutSec) {
                Write-Warning "[$Label] timed out after $TimeoutSec s; stopping the instances this script started."
                break
            }
            Start-Sleep -Seconds 2
        }
    }
}
finally {
    foreach ($p in $Started) {
        if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    }
}

if ($DryRun) { Write-Host "[$Label] dry run: nothing launched; the audio endpoint is never touched."; exit 0 }

# Gather each copy's debug log and compare them.
$logs = @()
foreach ($d in $dirs) {
    $log = Get-ChildItem -Path $d.User, $d.ExeDir -Recurse -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($log) {
        $dest = Join-Path $Run ("inst{0}.log" -f $d.Index)
        Copy-Item $log.FullName $dest -Force
        $logs += $dest
    } else {
        Write-Warning "[$Label] no debug log found for instance $($d.Index)"
    }
}
if ($logs.Count -lt 2) { Write-Warning "[$Label] fewer than two logs; nothing to compare."; exit 1 }
$unsealed = @(if ($Seal -or $LanRoom) { $logs | Where-Object { -not (Select-String -LiteralPath $_ -Pattern 'match carries a seal' -SimpleMatch -Quiet) } })
if ($unsealed.Count -gt 0) { Write-Warning "[$Label] played without a seal: $($unsealed -join ', ')"; exit 1 }

Write-Host "[$Label] comparing frame checksums"
$compareScript = Join-Path $ToolDir 'compare_fcrc.py'
$compareArgs = @()
if ($RequireRollbacks -and (Select-String -Path $compareScript -Pattern 'require-rollbacks' -SimpleMatch -Quiet)) {
    $compareArgs += '--require-rollbacks'
}
$compareArgs += $logs
& py -I $compareScript @compareArgs
$compareExit = $LASTEXITCODE
if ($compareExit -eq 0 -and $WeatherTrace -and $VeinholeWake -gt 0) {
    & py -I (Join-Path $ToolDir 'compare_weather.py') --frames $Frames @logs
    $compareExit = $LASTEXITCODE
}

# Packet bundling, from the copies' own NETBUNDLE lines (the last one of each copy) and the relay's counts.
foreach ($d in $dirs) {
    $log = Join-Path $Run ("inst{0}.log" -f $d.Index)
    if (Test-Path $log) {
        $last = Select-String -Path $log -Pattern 'NETBUNDLE' | Select-Object -Last 1
        if ($last) { Write-Host ("[$Label] inst{0}: {1}" -f $d.Index, ($last.Line -replace '^\[[^\]]*\]\s*', '')) }
        else { Write-Host ("[$Label] inst{0}: no NETBUNDLE line" -f $d.Index) }
    }
}
$statsFile = Join-Path $Run 'relay_stats.json'
if ($relay -or $EpicRoom) {
    if (Test-Path $statsFile) {
        $st = Get-Content $statsFile -Raw | ConvertFrom-Json
        $recv = 0; $drop = 0; $sent = 0
        foreach ($route in $(if ($EpicRoom) { $st } else { $st.PSObject.Properties.Value })) { $recv += $route.received; $drop += $route.dropped; $sent += $route.sent }
        Write-Host ("[$Label] relay datagrams: received {0}, dropped {1}, forwarded {2}" -f $recv, $drop, $sent)
    } else {
        Write-Warning "[$Label] relay_stats.json was not written"
    }
}

$syncLogs = @(Get-ChildItem -Path $Run -Recurse -Filter 'SYNC_*.LOG' -ErrorAction SilentlyContinue)
if ($syncLogs.Count -ge 2) {
    Write-Host "[$Label] out-of-sync reports found; running syncdiff"
    & py -I (Join-Path $RepoDir 'tools\syncdiff\syncdiff.py') @($syncLogs.FullName)
}
Write-Host "[$Label] comparison exit $compareExit; results under $Run"
exit $compareExit
