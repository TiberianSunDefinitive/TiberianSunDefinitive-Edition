<#
  View diagnosis run: starts a campaign mission from a scratch copy of the install, takes shots of the
  presented frame at set game frames, and keeps the debug log. Never touches the game folder: the game
  runs from -Scratch (a copy of the data), SUN.INI and SPAWN.INI there are per-run files.
  Runs only through run_isolated.ps1 -Kind script (private desktop; the audio endpoint is never touched: a build with
  the [Benchmark] Background key opens no audio device, an older one has only its own audio session muted).
#>
param(
    [string]$Worktree = '',     # default: <DEV>\_worktrees\dogma-1203
    [string]$Scratch = '',     # default: <MEDIA>\_scratch\_scratch_dogma\SUN (moved out of C:\Westwood by the project cleanup)
    [string]$Scenario = 'FSGDI05.MAP',
    [Parameter(Mandatory = $true)][string]$Label,
    [int]$Width = 3840,
    [int]$Height = 2160,
    [string]$ShotFrames = '30',
    [string]$ShotViews = '',
    [int]$Frames = 60,
    [int]$TimeoutSec = 300,
    [int]$Firestorm = 1,
    [switch]$RevealAll,
    [string]$ShotType = "",
    [string]$IniSet = "",
    [string]$SlotReserve = "yes",
    [string]$Exe = ''      # build to test instead of the worktree's RunOut\Game.exe (run_isolated.ps1 passes it)
)
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'isolation.ps1')
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) '..\paths.ps1')
if (-not $Worktree) { $Worktree = "$SunWorktrees\dogma-1203" }
if (-not $Scratch) { $Scratch = "$SunMedia\_scratch\_scratch_dogma\SUN" }
Assert-IsolatedDesktop
$bg = if ($env:SUN_ISO_AUDIO_MODE -eq 'key') { 'yes' } else { 'no' }
$OutDir = Join-Path "$SunMod\docs\_triage\dogma-wide-view" $Label
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null


$exe = Join-Path $Scratch 'Game.exe'
$srcExe = if ($Exe) { $Exe } else { Join-Path $Worktree 'RunOut\Game.exe' }
Copy-Item $srcExe $exe -Force
if (Test-Path (Join-Path (Split-Path -Parent $srcExe) 'Game.pdb')) { Copy-Item (Join-Path (Split-Path -Parent $srcExe) 'Game.pdb') (Join-Path $Scratch 'Game.pdb') -Force }
if (Test-Path (Join-Path (Split-Path -Parent $srcExe) 'Language.dll')) { Copy-Item (Join-Path (Split-Path -Parent $srcExe) 'Language.dll') (Join-Path $Scratch 'Language.dll') -Force }

$sunIni = Join-Path $Scratch 'SUN.INI'
if (-not (Test-Path "$sunIni.orig")) { Copy-Item "$SunGame\SUN.INI" "$sunIni.orig" -Force }
$sun = Get-Content "$sunIni.orig"
$sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' -replace '^(?i)Video.Windowed=.*$', 'Video.Windowed=yes' `
            -replace '^(?i)ScreenWidth=.*$', "ScreenWidth=$Width" -replace '^(?i)ScreenHeight=.*$', "ScreenHeight=$Height" `
            -replace '^(?i)WindowWidth=.*$', "WindowWidth=$Width" -replace '^(?i)WindowHeight=.*$', "WindowHeight=$Height"
foreach ($kv in ($IniSet -split ',' | Where-Object { $_ })) { $k, $v = $kv -split '=', 2; $sun = $sun -replace "^(?i)$k=.*$", "$k=$v" }
Set-Content -Path $sunIni -Value $sun -Encoding ASCII
# Discord and the registry path write forced off in the INI the game will read (tests never reach the owner's Discord; bench\README.md).
Set-DiscordOffInIni -IniPath $sunIni

$ra = if ($RevealAll) { "yes" } else { "no" }
$fs = if ($Firestorm) { 'yes' } else { 'no' }
$spawn = @"
[Settings]
Name=Diag
Scenario=$Scenario
IsSinglePlayer=yes
CampaignID=-1
Side=0
Color=0
GameSpeed=0
Seed=12345
Firestorm=$fs
DifficultyModeHuman=1
DifficultyModeComputer=1
SkipScoreScreen=yes
AutoSaveGame=0

[Benchmark]
BenchmarkFrames=$Frames
Background=$bg
ShotFrames=$ShotFrames
ShotViews=$ShotViews
ShotDir=$OutDir
RevealAll=$ra
ShotType=$ShotType
SlotReserve=$SlotReserve
"@
Set-Content -Path (Join-Path $Scratch 'SPAWN.INI') -Value $spawn -Encoding ASCII
Get-ChildItem (Join-Path $Scratch 'Debug') -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue | Remove-Item -Force

$proc = $null
try {
    $start = Get-Date
    $proc = Start-Process -FilePath $exe -ArgumentList '-SPAWN','-MULTIINSTANCE' -WorkingDirectory $Scratch -PassThru
    if (-not $proc.WaitForExit($TimeoutSec * 1000)) {
        Write-Warning "[$Label] timed out after $TimeoutSec s; stopping the process this script started."
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
        $proc.WaitForExit(10000) | Out-Null
    }
    Write-Host ("[$Label] exited after {0:N1} s, code {1}" -f ((Get-Date) - $start).TotalSeconds, $proc.ExitCode)
}
finally {
    Remove-Item (Join-Path $Scratch 'SPAWN.INI') -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 500
$log = Get-ChildItem (Join-Path $Scratch 'Debug') -Filter 'DEBUG_*.LOG' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($log) { Copy-Item $log.FullName (Join-Path $OutDir 'debug.log') -Force; Write-Host "[$Label] log: $OutDir\debug.log" }
else { Write-Warning "[$Label] no debug log" }
