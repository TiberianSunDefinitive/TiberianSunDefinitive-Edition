<#
  The only way to run the game in a test. The owner neither sees, hears nor feels the run.

  What it does
    1. Records the owner's desktop state (foreground window, cursor position, clip rectangle, cursor visibility,
       default audio endpoint mute and volume) and samples it every 200 ms until the end (Watcher, isolation.ps1).
       The endpoint is only ever READ.
    2. Creates a private Windows desktop (CreateDesktop) and starts the inner script on it with CreateProcess
       (STARTUPINFO.lpDesktop), inside a job object. Windows on that desktop receive none of the owner's input and
       cannot cover the owner's screen. The inner script, the game, the soak copies and the relay all inherit it.
    3. Audio: if the exe carries the engine's [Benchmark] Background key the game opens no audio device. If it does
       not (an older build), only the audio sessions of this run's own processes are muted
       (ISimpleAudioVolume, read back), as soon as they appear. If neither can be confirmed the run is refused.
    4. Enforces a timeout. On any exit path (finish, timeout, Ctrl+C, error) it asks its own windows to close, then
       ends its own job (the harness and everything it started) and closes its own desktop. It never touches a
       window or process it did not start.
    4b. Discord and other per-user integrations: a private desktop does not isolate named pipes, so a test game could
       reach the owner's real Discord. The inner scripts force [CnCNet] DiscordStatus/DiscordInvites/WritePathToRegistry
       to 0 in the SUN.INI of the folder they run (Set-DiscordOffInIni, isolation.ps1; verified by read-back; never the
       install) and record it in results\<Label>_discord.txt. This script then (a) stops the run at once if a game
       process exists with no such record, (b) compares the NAMES of HKCU\Software\Classes\discord-* subkeys (and
       HKCU\SOFTWARE\TiberianSun InstallPath) before and after and treats a new one as a violation, removing only what
       the run created, (c) scans the run's debug logs for Discord pipe/handshake/status lines. Never opens a pipe.
    5. Writes results\<Label>_isolation.txt (what the watcher saw) and returns the inner script's exit code.
       Exit 97 = the watcher recorded a violation attributable to the test and the run was stopped (see the comment above
       the Watcher class in isolation.ps1); 124 = timeout; 98 = refused.

  Examples
    run_isolated.ps1 -Kind bench -Exe C:\Westwood\SUN-dev\work\_scratch\iso\Game.exe -Label a -Frames 300 -Shots -ShotFrames 120,290
    run_isolated.ps1 -Kind soak  -Exe <RunOut\Game.exe> -Label s -Instances 2 -Frames 600 -Loss 5
    run_isolated.ps1 -Kind script -Script C:\path\run_movie_check.ps1 -Exe <Game.exe> -Label m <that script's parameters>

  Kind bench   runs bench\run_bench.ps1        (same parameters as before, plus -GameDir/-DataDir/-Renderer/...)
  Kind soak    runs tools\netsoak\run_soak.ps1 (-SoakScript names another copy, e.g. a worktree's)
  Kind script  runs any script that starts the game; it must call Assert-IsolatedDesktop (isolation.ps1) first.
  -Exe is required for all three: it is how the audio mode is decided.
#>
param(
    [ValidateSet('bench', 'soak', 'script')][string]$Kind = 'bench',
    [string]$Script = '',
    [string]$SoakScript = '',   # default: <DEV>\OpenTS-src\tools\netsoak\run_soak.ps1
    [Parameter(Mandatory = $true)][string]$Exe,
    [string]$Label = ('iso_' + (Get-Date -Format 'yyyyMMdd_HHmmss')),
    [int]$TimeoutSec = 900,
    [int]$GraceSec = 120,          # the whole run is stopped this long after -TimeoutSec
    [string]$ResultsDir = '',
    [string]$InstallDir = '',     # default: the game folder of paths.json
    [Parameter(ValueFromRemainingArguments = $true)]$Rest
)

$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $BenchDir 'isolation.ps1')
. (Join-Path $BenchDir '..\paths.ps1')
if (-not $SoakScript) { $SoakScript = "$SunEngine\tools\netsoak\run_soak.ps1" }
if (-not $InstallDir) { $InstallDir = $SunGame }
if (-not $ResultsDir) { $ResultsDir = Join-Path $BenchDir 'results' }
New-Item -ItemType Directory -Force -Path $ResultsDir | Out-Null

function Quote-Arg([string]$a) {
    if ($a -match '[\s"]' -or $a -eq '') { return '"' + ($a -replace '"', '\"') + '"' }
    return $a
}

# ---- decide the audio mode, or refuse --------------------------------------------------------------
$Exe = (Resolve-Path $Exe).Path
$InstallFull = (Resolve-Path $InstallDir).Path.TrimEnd('\')
if ((Split-Path -Parent $Exe).TrimEnd('\') -ieq $InstallFull) {
    Write-Host "REFUSED: $Exe lives in the install folder. Copy the build to a scratch folder first; a test never runs from, or writes to, the install."
    exit 98
}
$hasKey = Test-ExeHasBackgroundKey $Exe
# The session mute runs in both modes: in 'key' mode it catches an inner script that launched without
# Background=yes (no -SPAWN, a key-off comparison run), so nothing of ours is ever audible.
$appMute = New-Object SunIso.AppMute
if ($hasKey) {
    $AudioMode = 'key'
    Write-Host "[$Label] audio: the exe has [Benchmark] Background; it opens no audio device (own sessions are muted too if any appear)."
    if (-not $appMute.Ready()) { $appMute = $null }
} else {
    $AudioMode = 'session'
    if (-not $appMute.Ready()) {
        Write-Host "REFUSED: the exe has no Background key and the per-process audio session mute cannot be used here (audio sessions cannot be enumerated). Nothing was started."
        exit 98
    }
    Write-Host "[$Label] audio: older build without Background; only this run's own audio sessions are muted (never the endpoint)."
}

$inner = switch ($Kind) {
    'bench' { Join-Path $BenchDir 'run_bench.ps1' }
    'soak'  { $SoakScript }
    'script' { $Script }
}
if (-not $inner -or -not (Test-Path $inner)) { Write-Host "REFUSED: the script to run ('$inner') was not found."; exit 98 }
$inner = (Resolve-Path $inner).Path
# Discord: an inner script that starts the game must force the Discord keys off in the SUN.INI it launches with.
# (bench is ours and does. soak and script kinds are checked here so a copy without the call is refused before anything starts.)
if ($Kind -ne 'bench' -and -not ((Get-Content -LiteralPath $inner -Raw) -match 'Set-DiscordOffInIni')) {
    Write-Host "REFUSED: $inner does not call Set-DiscordOffInIni (isolation.ps1) on the SUN.INI the game will read. A test must never reach the owner's Discord; add the call right before launching (see bench\README.md, 'Tests never reach the owner's Discord'). Nothing was started."
    exit 98
}

# ---- the inner command line ------------------------------------------------------------------------
$pass = New-Object System.Collections.ArrayList
foreach ($a in @('-Exe', $Exe, '-Label', $Label, '-TimeoutSec', "$TimeoutSec")) { $null = $pass.Add($a) }
foreach ($a in @($Rest)) { if ($null -ne $a) { $null = $pass.Add([string]$a) } }
$ps = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
$cmd = (Quote-Arg $ps) + ' -NoProfile -NonInteractive -ExecutionPolicy Bypass -File ' + (Quote-Arg $inner) + ' ' + (($pass | ForEach-Object { Quote-Arg $_ }) -join ' ')

$token = [guid]::NewGuid().ToString('N')
$deskName = 'SunIso_{0}_{1}' -f $PID, $token.Substring(0, 8)
$LogFile = Join-Path $ResultsDir "${Label}_isolated.log"
$IsoReport = Join-Path $ResultsDir "${Label}_isolation.txt"
$env:SUN_ISO_TOKEN = $token
$env:SUN_ISO_AUDIO_MODE = $AudioMode
$env:SUN_ISO_RESULTS = $ResultsDir

# ---- Discord: record file the inner scripts write, and the registry baseline (names only) -------------
$DiscordRecord = Join-Path $ResultsDir "${Label}_discord.txt"
Remove-Item -LiteralPath $DiscordRecord -Force -ErrorAction SilentlyContinue
$env:SUN_ISO_DISCORD_RECORD = $DiscordRecord
$discordBase = Get-DiscordClassKeyNames
$tsBase = Get-TsInstallPathState
if ($null -eq $discordBase -or -not $tsBase.Readable) {
    Remove-Item Env:SUN_ISO_TOKEN, Env:SUN_ISO_AUDIO_MODE, Env:SUN_ISO_RESULTS, Env:SUN_ISO_DISCORD_RECORD -ErrorAction SilentlyContinue
    Write-Host "REFUSED: the registry baseline (HKCU\Software\Classes discord-* names, HKCU\SOFTWARE\TiberianSun) cannot be read, so Discord isolation cannot be verified. Nothing was started."
    exit 98
}
$runStart = Get-Date
$discordLiveViolation = $null

$watcher = New-Object SunIso.Watcher
$job = [IntPtr]::Zero; $desk = [IntPtr]::Zero; $hproc = [IntPtr]::Zero
$exitCode = 1; $timedOut = $false; $violated = $false; $cleaned = $false; $stoppedByViolation = $false
$read = 0L

function Show-NewLog {
    if (-not (Test-Path $LogFile)) { return }
    try {
        $fs = [System.IO.File]::Open($LogFile, 'Open', 'Read', 'ReadWrite')
        try {
            if ($fs.Length -gt $script:read) {
                $fs.Position = $script:read
                $buf = New-Object byte[] ($fs.Length - $script:read)
                $n = $fs.Read($buf, 0, $buf.Length)
                $script:read += $n
                $text = [System.Text.Encoding]::Default.GetString($buf, 0, $n)
                if ($text.Length -gt 0) { Write-Host -NoNewline $text }
            }
        } finally { $fs.Dispose() }
    } catch { }
}

function Stop-Mine {
    if ($script:cleaned) { return }
    $script:cleaned = $true
    try {
        if ($script:job -ne [IntPtr]::Zero) {
            # Ask our own windows to close (our desktop only), give them a few seconds, then end our own job.
            $pids = [SunIso.Native]::JobPids($script:job)
            # After a violation the job is ended at once: no grace period while something of ours may be disturbing the owner.
            if ($pids.Count -gt 0 -and $script:desk -ne [IntPtr]::Zero -and -not $script:stoppedByViolation) {
                $null = [SunIso.Native]::CloseWindowsOnDesktop($script:desk, $pids)
                $until = (Get-Date).AddSeconds(6)
                while ((Get-Date) -lt $until -and [SunIso.Native]::JobPids($script:job).Count -gt 0) { Start-Sleep -Milliseconds 100 }
            }
            [SunIso.Native]::KillJob($script:job)
            $until = (Get-Date).AddSeconds(10)
            while ((Get-Date) -lt $until -and [SunIso.Native]::JobPids($script:job).Count -gt 0) { Start-Sleep -Milliseconds 100 }
        }
    } catch { Write-Host "cleanup: $_" }
}

try {
    # ---- baseline, then the watcher ------------------------------------------------------------------
    $endpointStart = Get-EndpointState
    $watcher.Baseline()
    Write-Host "[$Label] start state: endpoint $endpointStart; foreground $($watcher.BaselineFg); cursor $($watcher.BaselineCursor) clip $($watcher.BaselineClip)"

    $job = [SunIso.Native]::MakeJob()
    $desk = [SunIso.Native]::MakeDesktop($deskName)
    $watcher.Start($job, $desk, $deskName)

    Write-Host "[$Label] private desktop WinSta0\$deskName; running: $cmd"
    $pid0 = 0
    $hproc = [SunIso.Native]::Start($cmd, $BenchDir, "WinSta0\$deskName", $job, $LogFile, [ref]$pid0)
    $t0 = Get-Date

    $lastTail = Get-Date
    $lastDisc = Get-Date
    $lastMute = [DateTime]::MinValue
    $muteFailed = $false
    while (-not [SunIso.Native]::WaitExit($hproc, 10)) {
        if ($appMute -and ((Get-Date) - $lastMute).TotalMilliseconds -ge 50) {
            $null = $appMute.Pass([SunIso.Native]::JobPids($job)); $lastMute = Get-Date
            if ($appMute.Failures -gt 0) {
                $muteFailed = $true
                Write-Host "[$Label] REFUSED mid-run: an audio session of ours could not be muted (read back unmuted); stopping my own processes."
                break
            }
        }
        # Fail closed: a watcher thread that has not completed a sample for 3 s (hung or dead) is blind.
        if (($watcher.NowMs() - $watcher.LastSampleOkMs) -gt 3000) {
            $stoppedByViolation = $true
            $null = $watcher.Violations.Add("the watcher completed no sample for over 3 s; it cannot see the owner's desktop, so the run is stopped")
            Write-Host "[$Label] ISOLATION VIOLATION: watcher stalled; stopping my own processes."
            break
        }
        if ($watcher.Violations.Count -gt 0) {
            $stoppedByViolation = $true
            Write-Host "[$Label] ISOLATION VIOLATION: $($watcher.Violations[0]); stopping my own processes."
            break
        }
        # Discord guard every 0.5 s: a game process with no forced-off SUN.INI, or a new discord-* class key.
        if (((Get-Date) - $lastDisc).TotalMilliseconds -ge 500) {
            $lastDisc = Get-Date
            try { $discordLiveViolation = Get-DiscordLiveViolation ([SunIso.Native]::JobPids($job)) $DiscordRecord $discordBase } catch { $discordLiveViolation = "the Discord guard failed ($($_.Exception.GetType().Name)); the run is stopped because Discord isolation cannot be verified" }
            if ($discordLiveViolation) {
                $stoppedByViolation = $true
                Write-Host "[$Label] DISCORD ISOLATION VIOLATION: $discordLiveViolation; stopping my own processes."
                break
            }
        }
        if (((Get-Date) - $lastTail).TotalMilliseconds -ge 500) { Show-NewLog; $lastTail = Get-Date }
        if (((Get-Date) - $t0).TotalSeconds -ge ($TimeoutSec + $GraceSec)) {
            $timedOut = $true
            Write-Host "[$Label] TIMEOUT after $($TimeoutSec + $GraceSec) s; stopping my own processes."
            break
        }
    }
    Show-NewLog
    if ($muteFailed) { $exitCode = 98 } elseif ($stoppedByViolation) { $exitCode = 97 } elseif ($timedOut) { $exitCode = 124 } else { $exitCode = [SunIso.Native]::ExitCode($hproc) }
}
catch {
    Write-Host "[$Label] error: $_"
    $exitCode = 99
}
finally {
    Stop-Mine
    Show-NewLog
    $watcher.Stop()
    if ($hproc -ne [IntPtr]::Zero) { [SunIso.Native]::Close($hproc) }
    if ($desk -ne [IntPtr]::Zero) { [SunIso.Native]::DropDesktop($desk) }
    if ($job -ne [IntPtr]::Zero) { [SunIso.Native]::Close($job) }
    Remove-Item Env:SUN_ISO_TOKEN, Env:SUN_ISO_AUDIO_MODE, Env:SUN_ISO_RESULTS, Env:SUN_ISO_DISCORD_RECORD -ErrorAction SilentlyContinue
}

# ---- end-of-run self-check -------------------------------------------------------------------------
$endpointEnd = Get-EndpointState
$violations = New-Object System.Collections.ArrayList
foreach ($v in $watcher.Violations) { $null = $violations.Add($v) }
if ($endpointEnd -ne $watcher.BaselineEndpoint) { $null = $violations.Add("endpoint audio state at the end is $endpointEnd, was $($watcher.BaselineEndpoint)") }

# ---- Discord end-of-run check ----------------------------------------------------------------------
$discordViolations = New-Object System.Collections.ArrayList
$discordReport = New-Object System.Collections.ArrayList
if ($discordLiveViolation) { $null = $discordViolations.Add($discordLiveViolation) }
try {
    $rec = Get-DiscordRecordInfo $DiscordRecord
    $runDirs = @($rec.Dirs) + @(Split-Path -Parent $Exe)
    if ($rec.Forced -gt 0) {
        $null = $discordReport.Add("discord forced off    : yes, in $($rec.Forced) SUN.INI file(s) before launch, read back ok (DiscordStatus=0, DiscordInvites=0, WritePathToRegistry=0 in [CnCNet])")
        foreach ($l in $rec.Lines) { $null = $discordReport.Add("  record: $l") }
    } else {
        $null = $discordReport.Add("discord forced off    : NO record (no SUN.INI was prepared through Set-DiscordOffInIni)")
    }
    # registry: names only
    $after = Get-DiscordClassKeyNames
    if ($null -eq $after) {
        $null = $discordViolations.Add("the discord-* class keys could not be read at the end of the run; isolation not verified")
        $null = $discordReport.Add("registry discord-*    : unreadable at the end")
    } else {
        $new = Get-NewNames $discordBase $after
        $null = $discordReport.Add("registry discord-*    : before $(@($discordBase).Count) key(s), after $(@($after).Count) key(s), new: " + $(if ($new.Count) { $new -join ', ' } else { 'none' }))
        foreach ($n in $new) {
            $cmd = Get-DiscordClassKeyCommand $n
            $mine = Test-PathInDirs $cmd $runDirs
            if ($mine -and (Remove-DiscordClassKey $n)) {
                $null = $discordViolations.Add("the run created HKCU\Software\Classes\$n (launch command points into this run's folder); removed that key only")
            } else {
                $null = $discordViolations.Add("a new HKCU\Software\Classes\$n appeared during the run; its launch command does not point into this run's folders, so it was LEFT in place (it may be the owner's own Discord registering a game)")
            }
        }
    }
    $tsNow = Get-TsInstallPathState
    if ($tsNow.Readable -and ($tsNow.KeyExists -ne $tsBase.KeyExists -or $tsNow.Value -ne $tsBase.Value)) {
        if (Test-PathInDirs ($tsNow.Value + '\') $runDirs) {
            $ok = Restore-TsInstallPath $tsBase
            $null = $discordViolations.Add("the run changed HKCU\SOFTWARE\TiberianSun InstallPath to a folder of this run; " + $(if ($ok) { 'restored to the value it had before' } else { 'RESTORE FAILED' }))
        } else {
            $null = $discordViolations.Add("HKCU\SOFTWARE\TiberianSun InstallPath changed during the run but not to a folder of this run (left as is; the owner's own game may have written it)")
        }
    }
    $null = $discordReport.Add("registry TiberianSun  : InstallPath " + $(if ($tsNow.Readable) { 'checked' } else { 'unreadable' }))
    # debug logs: a Discord pipe-opened (or any status/handshake/registered) line
    $hits = Find-DiscordLogHits $runDirs $runStart $ResultsDir $Label
    $null = $discordReport.Add("debug log scan        : $($script:DiscordScanned) log file(s) scanned, Discord activity lines: $($hits.Count)")
    foreach ($h in ($hits | Select-Object -First 5)) { $null = $discordViolations.Add("the run's debug log shows Discord activity ($h): the test reached out to Discord") }
} catch {
    $null = $discordViolations.Add("the Discord end-of-run check failed ($($_.Exception.Message)); isolation not verified")
}
foreach ($v in $discordViolations) { $null = $violations.Add("DISCORD: $v") }
$report = New-Object System.Text.StringBuilder
$null = $report.AppendLine("label=$Label kind=$Kind audio=$AudioMode desktop=$deskName exit=$exitCode timedOut=$timedOut")
$null = $report.AppendLine("command: $cmd")
if ($appMute) { $null = $report.AppendLine("per-process audio: " + $appMute.Summary()) }
$null = $report.AppendLine("end endpoint        : $endpointEnd")
$null = $report.AppendLine("job processes left : " + ($(if ($job -ne [IntPtr]::Zero) { 'job handle closed (kill-on-close)' } else { 'none' })))
foreach ($l in $discordReport) { $null = $report.AppendLine($l) }
$null = $report.Append($watcher.Report())
if ($violations.Count -gt 0) { $null = $report.AppendLine("RESULT: ISOLATION FAILURE (" + $violations.Count + ")") } else { $null = $report.AppendLine("RESULT: isolation held: nothing of ours was foreground or on the owner's desktop, no clip change, no attributed hidden cursor, endpoint unchanged") }
Set-Content -Path $IsoReport -Value $report.ToString() -Encoding ASCII
Write-Host "[$Label] isolation report: $IsoReport"
if ($violations.Count -gt 0) {
    Write-Host "[$Label] ISOLATION FAILURE:"
    $violations | Select-Object -First 5 | ForEach-Object { Write-Host "  $_" }
    if ($exitCode -eq 0 -or $discordViolations.Count -gt 0) { $exitCode = 97 }
} else {
    Write-Host "[$Label] isolation held ($($watcher.Samples) samples, endpoint '$endpointEnd' unchanged; Discord forced off in $($rec.Forced) INI, no new discord-* key, no Discord line in the logs)."
}
exit $exitCode
