<#
  Control run for the isolation watcher: NO test, NO game, NO process started. Only the watcher samples the owner's
  desktop for -Seconds (default 600) and records what it sees, with the foreground PROCESS NAME at each event
  (never a window title, typed text or anything else about what the owner is doing).
  The job object it watches is empty by construction, so every cursor-hidden or clip event it records happened with no
  test process alive: that is the owner's (or the system's) own activity.

    powershell -ExecutionPolicy Bypass -File watch_only.ps1 -Seconds 600 -Out results\watch_only_control.txt
#>
param([int]$Seconds = 600, [string]$Out = '')
$ErrorActionPreference = 'Stop'
$BenchDir = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $BenchDir 'isolation.ps1')
if (-not $Out) { $Out = Join-Path $BenchDir ('results\watch_only_' + (Get-Date -Format 'yyyyMMdd_HHmmss') + '.txt') }
$job = [SunIso.Native]::MakeJob()
$testish = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(Game|ts-spawn|run_isolated)' } | ForEach-Object { $_.ProcessName })
$w = New-Object SunIso.Watcher
$w.Baseline()
$t0 = Get-Date
$w.Start($job)
try { Start-Sleep -Seconds $Seconds } finally { $w.Stop() }
$testishEnd = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(Game|ts-spawn|run_isolated)' } | ForEach-Object { $_.ProcessName })
$hdr = New-Object System.Text.StringBuilder
$null = $hdr.AppendLine("watch-only control: no test started; empty job object; $Seconds s from $($t0.ToString('yyyy-MM-dd HH:mm:ss'))")
$null = $hdr.AppendLine("game-like process names alive at start: " + ($(if ($testish.Count) { $testish -join ',' } else { 'none' })) + "; at end: " + ($(if ($testishEnd.Count) { $testishEnd -join ',' } else { 'none' })))
$null = $hdr.AppendLine("(In this control the word VIOLATION marks an event the watcher would count against a test if one were running; none was.)")
Set-Content -Path $Out -Value ($hdr.ToString() + $w.Report()) -Encoding ASCII
[SunIso.Native]::Close($job)
Write-Host "written $Out"
