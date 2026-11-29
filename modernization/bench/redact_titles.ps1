<#
  Older isolation records (results\*_isolation.txt written before 2026-11-28) hold the owner's window titles after
  "title=". The watcher no longer records titles. This replaces every title="..." in those files with title="<redacted>".
  Run with -WhatIf style preview first: without -Apply it only lists the files and counts.
    powershell -ExecutionPolicy Bypass -File redact_titles.ps1 [-Apply]
#>
param([switch]$Apply)
$root = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'results'
foreach ($f in Get-ChildItem $root -Recurse -Filter '*_isolation.txt') {
    $t = [System.IO.File]::ReadAllText($f.FullName)
    # Greedy to the LAST quote on the line: some titles contain quotes themselves (only "  (not ours)" follows a title).
    $rx = '(?m)title=".*"'
    $n = ([regex]::Matches($t, $rx)).Count
    if ($n -eq 0) { continue }
    Write-Host "$($f.FullName): $n title(s)"
    if ($Apply) { [System.IO.File]::WriteAllText($f.FullName, [regex]::Replace($t, $rx, 'title="<redacted>"'), [System.Text.Encoding]::ASCII) }
}
