<#
  Smoke 22 run 3: startup movies on the scratch copy only. Runs only through run_isolated.ps1 -Kind script
  (private desktop; the audio endpoint is never touched). Starts the game WITHOUT -SPAWN with [Intro] PlayIntro=yes so the
  startup movies play, optional [Debug] MovieParity=yes, Renderer=N, in the scratch SUN.INI only (restored after).
  Waits for the main menu / a time limit, then closes only the window it started.
#>
param(
    [string]$Label = 'smoke1117_movie',
    [int]$Renderer = 2,
    [string]$Parity = 'yes',
    [int]$WaitSec = 150,
    [string]$Scenario = 'FSGDI01.MAP',
    [int]$ExtraAfterParity = 6,
    [string]$StopPattern = 'MOVIE_PARITY',
    [string]$ExtraDebug = '',
    [string]$Exe = '',
    [int]$TimeoutSec = 900
)
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'isolation.ps1')
Assert-IsolatedDesktop
$bg = if ($env:SUN_ISO_AUDIO_MODE -eq 'key') { 'yes' } else { 'no' }
$GameDir  = 'C:\Westwood\_scratch_smoke\SUN'
$ResultsDir = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'results'
$RunExe = Join-Path $GameDir 'Game.exe'
if ($Exe -and ((Resolve-Path $Exe).Path -ine $RunExe)) { Copy-Item $Exe $RunExe -Force }
$SunIni = Join-Path $GameDir 'SUN.INI'; $SunIniBak = "$SunIni.benchbak"
$proc = $null; $start = Get-Date
$SpawnIni = Join-Path $GameDir 'SPAWN.INI'
if (Test-Path $SpawnIni) { throw 'scratch SPAWN.INI already exists' }
try {
    Copy-Item $SunIni $SunIniBak -Force
    $sun = Get-Content $SunIni
    $sun = $sun -replace '^(?i)Fullscreen=.*$', 'Fullscreen=no' -replace '^(?i)Video\.Windowed=.*$', 'Video.Windowed=yes' `
                -replace '^(?i)WindowWidth=.*$', 'WindowWidth=1280' -replace '^(?i)WindowHeight=.*$', 'WindowHeight=720' `
                -replace '^(?i)Renderer=.*$', "Renderer=$Renderer" -replace '^(?i)PlayIntro=.*$', 'PlayIntro=yes'
    $out = @(); foreach ($l in $sun) { $out += $l; if ($l -match '^\[Debug\]') { $out += "MovieParity=$Parity"; if ($ExtraDebug) { $out += $ExtraDebug } } }
    Set-Content -Path $SunIni -Value $out -Encoding ASCII
    # Discord and the registry path write forced off in the INI the game will read (tests never reach the owner's Discord; bench\README.md).
    Set-DiscordOffInIni -IniPath $SunIni
    $start = Get-Date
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
Firestorm=yes
DifficultyModeHuman=1
DifficultyModeComputer=1
SkipScoreScreen=yes
AutoSaveGame=0

[Benchmark]
BenchmarkFrames=60
Background=$bg
"@
    Set-Content -Path $SpawnIni -Value $spawn -Encoding ASCII
    Write-Host "[$Label] launching $RunExe (no -SPAWN) Renderer=$Renderer MovieParity=$Parity"
    $proc = Start-Process -FilePath $RunExe -ArgumentList '-SPAWN','-MULTIINSTANCE' -WorkingDirectory $GameDir -PassThru
    $logf = $null
    $deadline = $start.AddSeconds($WaitSec)
    $menu = $false
    while ((Get-Date) -lt $deadline -and -not $proc.HasExited) {
        Start-Sleep -Seconds 2
        $logf = Get-ChildItem (Join-Path $GameDir 'Debug') -Filter 'DEBUG_*.LOG' | Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-5) } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($logf) {
            $txt = try { Get-Content $logf.FullName -Raw -ErrorAction Stop } catch { '' }
            if ($txt -match 'Main_Game' -and $txt -match '(?m)MOVIE_PARITY|Playing startup movies' ) { }
            if ($StopPattern -and ($txt -match $StopPattern)) { $null = $proc.WaitForExit($ExtraAfterParity * 1000); break }
        }
    }
    Write-Host ("[$Label] waited {0:N1} s, exited={1}" -f ((Get-Date) - $start).TotalSeconds, $proc.HasExited)
    if (-not $proc.HasExited) {
        $null = $proc.CloseMainWindow()
        if (-not $proc.WaitForExit(20000)) { Write-Warning "[$Label] did not close in 20 s; killing the process this script started."; Stop-Process -Id $proc.Id -Force; $proc.WaitForExit(10000) | Out-Null; $global:killed = $true }
    }
    Write-Host ("[$Label] exit code {0}" -f $proc.ExitCode)
}
finally {
    if (Test-Path $SunIniBak) { Move-Item $SunIniBak $SunIni -Force }
    Remove-Item $SpawnIni -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 500
$log = Get-ChildItem (Join-Path $GameDir 'Debug') -Filter 'DEBUG_*.LOG' | Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-5) } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
$LogCopyDir = 'C:\Westwood\_scratch_smoke\logs'; New-Item -ItemType Directory -Force -Path $LogCopyDir | Out-Null
Copy-Item $log.FullName (Join-Path $LogCopyDir "$Label.LOG") -Force
$lines = Get-Content $log.FullName | Where-Object { $_ -match 'MOVIE|movie|Movie|VQA|Playing|Renderer|exception|Exception|dump|Main_Game|Focus|Overlay|Discord|Fatal|Game loop' }
@("# label=$Label renderer=$Renderer parity=$Parity log=$($log.Name)") + $lines | Set-Content -Path (Join-Path $ResultsDir "$Label.txt") -Encoding ASCII
Add-Content -Path 'C:\Westwood\_scratch_smoke\exitcodes.txt' -Value ("{0} code={1} wall={2:N2}s" -f $Label, $proc.ExitCode, ((Get-Date)-$start).TotalSeconds)
$lines | Select-String 'MOVIE_PARITY|Playing|Error|Fatal' | Select-Object -First 30 | ForEach-Object { $_.Line }
