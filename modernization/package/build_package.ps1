<#
.SYNOPSIS
  Builds a distributable Tiberian Sun Definitive Edition package from the game folder, by manifest.json.

.DESCRIPTION
  Copies (never moves) the files the manifest lists for the chosen package into
  <DistRoot>/<version>-<full|public>/, then writes SHA256SUMS.txt, FILECOUNT.txt and PACKAGE-INFO.txt.
  The version is read from OpenTS-src/CMakeLists.txt (line: project(OpenTS VERSION x.y.z ...)).
  It stops with an error when:
    - a manifest entry matches no file,
    - a file that must never be packaged (Profiles, caches, backups, symbols, original data in the public package)
      would be included,
    - the destination folder already exists and holds files (nothing is overwritten).
  With -WhatIf it lists every file with its size and the totals, and copies nothing, creates nothing and hashes nothing.

.PARAMETER Kind
  full   = private use, includes the original Westwood/EA game data.
  public = no original archives, movies or music; the player needs their own game data (not playable alone).

.EXAMPLE
  powershell -NoProfile -File build_package.ps1 -Kind public -WhatIf
  powershell -NoProfile -File build_package.ps1 -Kind full
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param(
  [Parameter(Mandatory = $true)][ValidateSet('full', 'public')][string]$Kind,
  [string]$GameDir = '',     # default: the game folder of paths.json
  [string]$DistRoot = '',    # default: the dist folder of paths.json
  [string]$Manifest = '',
  [string]$CMakeFile = ''
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\paths.ps1')
if (-not $GameDir)  { $GameDir  = $SunGame }
if (-not $DistRoot) { $DistRoot = $SunDist }
$dryRun = [bool]$WhatIfPreference

if (-not $Manifest)  { $Manifest  = Join-Path $PSScriptRoot 'manifest.json' }
if (-not $CMakeFile) { $CMakeFile = Join-Path $SunEngine 'CMakeLists.txt' }

function Fail([string]$msg) { Write-Error $msg -ErrorAction Stop }

# ---- version from the engine ------------------------------------------------------------------------------
if (-not (Test-Path -LiteralPath $CMakeFile -PathType Leaf)) { Fail "Engine CMakeLists.txt not found: $CMakeFile" }
$cmakeText = Get-Content -LiteralPath $CMakeFile -Raw
$m = [regex]::Match($cmakeText, 'project\(\s*OpenTS\s+VERSION\s+([0-9]+(?:\.[0-9]+)*)')
if (-not $m.Success) { Fail "No 'project(OpenTS VERSION x.y.z' line in $CMakeFile" }
$version = $m.Groups[1].Value
$pre = [regex]::Match($cmakeText, 'set\(\s*OPENTS_VERSION_PRERELEASE\s+"([^"]+)"')
if ($pre.Success -and $pre.Groups[1].Value) { $version = "$version-$($pre.Groups[1].Value)" }

# ---- manifest -----------------------------------------------------------------------------------------------
if (-not (Test-Path -LiteralPath $Manifest -PathType Leaf)) { Fail "Manifest not found: $Manifest" }
$man = Get-Content -LiteralPath $Manifest -Raw -Encoding UTF8 | ConvertFrom-Json
$gameRoot = (Resolve-Path -LiteralPath $GameDir).Path.TrimEnd('\', '/')
$destName = "$version-$Kind"
$dest = Join-Path $DistRoot $destName

function Get-Rel([string]$full) {
  return $full.Substring($gameRoot.Length).TrimStart('\', '/').Replace('\', '/')
}
function Test-NameLike([string]$name, [object[]]$patterns) {
  foreach ($p in $patterns) { if ($name -like $p) { return $true } }
  return $false
}

# ---- resolve every entry for this package -------------------------------------------------------------------
$files = New-Object 'System.Collections.Generic.Dictionary[string,object]' ([StringComparer]::OrdinalIgnoreCase)
$missing = New-Object System.Collections.Generic.List[string]
$entryStats = New-Object System.Collections.Generic.List[object]
$excludePatterns = @($man.exclude)

foreach ($e in $man.entries) {
  if ($e.packages -notcontains $Kind) { continue }
  $found = @()
  $p = Join-Path $gameRoot $e.path
  # A project archive with a public_variant: the public package gets a build of part of it from game-src
  # (pack_game_data.ps1 -Archive X -Folders ...), not the file of the game folder. -WhatIf only sizes the members.
  $variant = $null
  if ($Kind -eq 'public' -and $e.PSObject.Properties['public_variant']) {
    $pv = $e.public_variant
    $srcDir = Join-Path (Join-Path $SunDev 'game-src') $pv.archive
    $mem = @()
    foreach ($fo in @($pv.folders)) {
      $fp = Join-Path $srcDir $fo
      if (Test-Path -LiteralPath $fp -PathType Container) {
        $mem += @(Get-ChildItem -LiteralPath $fp -File -Recurse -Force | Where-Object { $_.Extension -notin '.md', '.txt', '.csv' })
      }
    }
    if ($mem.Count -gt 0) {
      $bytes = [int64]0; foreach ($mm in $mem) { $bytes += [int64]$mm.Length }
      $variant = [pscustomobject]@{ Count = $mem.Count; Size = $bytes + 10 + 12 * $mem.Count; Archive = $pv.archive; Folders = @($pv.folders) }
    }
  }
  switch ($e.type) {
    'file' {
      if ($variant) { $found = @() }
      elseif (Test-Path -LiteralPath $p -PathType Leaf) { $found = @(Get-Item -LiteralPath $p -Force) }
    }
    'glob' {
      $found = @(Get-ChildItem -LiteralPath $gameRoot -File -Force | Where-Object { $_.Name -like $e.path })
    }
    'dir' {
      if (Test-Path -LiteralPath $p -PathType Container) {
        $gci = @{ LiteralPath = $p; File = $true; Force = $true }
        if ($e.recurse) { $gci['Recurse'] = $true }
        $found = @(Get-ChildItem @gci | Where-Object { Test-NameLike $_.Name @($e.include) })
      }
    }
    default { Fail "Manifest entry '$($e.path)' has unknown type '$($e.type)'" }
  }
  # drop backups and other excluded names
  $found = @($found | Where-Object { -not (Test-NameLike $_.Name $excludePatterns) })
  # also drop anything under a backup folder (a folder name that matches an exclude pattern)
  $found = @($found | Where-Object {
      $rel = Get-Rel $_.FullName
      $bad = $false
      foreach ($seg in ($rel -split '/')) { if (Test-NameLike $seg $excludePatterns) { $bad = $true; break } }
      -not $bad
    })
  if ($variant) {
    $rel = $e.path
    $files[$rel] = [pscustomobject]@{ Rel = $rel; Full = ''; Size = $variant.Size; Entry = $e.path; Class = $e.class; Licence = $e.licence; Variant = $variant }
    $entryStats.Add([pscustomobject]@{ Entry = "$($e.path) (public build of $($variant.Folders -join '+') from game-src, $($variant.Count) members)"; Class = $e.class; Licence = $e.licence; Files = 1; Bytes = $variant.Size })
    continue
  }
  if ($found.Count -eq 0) { $missing.Add("$($e.path)  [$($e.type), $($e.class)]"); continue }
  $bytes = 0L
  foreach ($f in $found) {
    $rel = Get-Rel $f.FullName
    if (-not $files.ContainsKey($rel)) {
      $files[$rel] = [pscustomobject]@{ Rel = $rel; Full = $f.FullName; Size = [int64]$f.Length; Entry = $e.path; Class = $e.class; Licence = $e.licence }
      $bytes += [int64]$f.Length
    }
  }
  $entryStats.Add([pscustomobject]@{ Entry = $e.path; Class = $e.class; Licence = $e.licence; Files = $found.Count; Bytes = $bytes })
}

if ($missing.Count -gt 0) {
  Write-Host "ERROR: $($missing.Count) manifest entries match no file in $gameRoot :" -ForegroundColor Red
  $missing | ForEach-Object { Write-Host "  MISSING  $_" -ForegroundColor Red }
  Fail "Package '$Kind' not built: manifest entries are missing."
}

# ---- deny list: files that must never be in a package -----------------------------------------------------
$deny = @($man.never_in_a_package)
if ($Kind -eq 'public') { $deny += @($man.never_in_public) }
$projectArchives = @($man.project_archives)   # the four project archives are not stock *.mix files
$violations = New-Object System.Collections.Generic.List[string]
foreach ($rel in $files.Keys) {
  if ($projectArchives -contains $rel) { continue }
  foreach ($d in $deny) {
    $hit = $false
    if ($d.EndsWith('/')) {
      if (($rel + '/').StartsWith($d, [StringComparison]::OrdinalIgnoreCase)) { $hit = $true }
    } elseif ($rel -like $d -or (Split-Path -Leaf $rel) -like $d) { $hit = $true }
    if ($hit) { $violations.Add("$rel  (denied by '$d')"); break }
  }
}
if ($violations.Count -gt 0) {
  Write-Host "ERROR: $($violations.Count) files are on the never-package list:" -ForegroundColor Red
  $violations | Select-Object -First 50 | ForEach-Object { Write-Host "  DENIED  $_" -ForegroundColor Red }
  Fail "Package '$Kind' not built: denied files would be included."
}

$sorted = @($files.Values | Sort-Object Rel)
$totalFiles = $sorted.Count
$totalBytes = [int64]0
foreach ($f in $sorted) { $totalBytes += $f.Size }

function Fmt-Bytes([int64]$b) { '{0:N0} bytes ({1:N2} GB)' -f $b, ($b / 1GB) }

# ---- WhatIf: list only -------------------------------------------------------------------------------------
if ($dryRun) {
  Write-Output "WHATIF package listing"
  Write-Output "package     : $Kind"
  Write-Output "version     : $version (from $CMakeFile)"
  Write-Output "game folder : $gameRoot"
  Write-Output "would write : $dest"
  if ($Kind -eq 'public') { Write-Output "note        : $($man.public_package_notice)" }
  Write-Output ""
  Write-Output "Per manifest entry (files, bytes, class, licence group)"
  foreach ($s in $entryStats) {
    Write-Output ('{0,7} files {1,16:N0} bytes  {2,-16} {3,-24} {4}' -f $s.Files, $s.Bytes, $s.Class, $s.Licence, $s.Entry)
  }
  Write-Output ""
  Write-Output "Every file (size in bytes, then path relative to the game folder)"
  foreach ($f in $sorted) { Write-Output ('{0,14}  {1}' -f $f.Size, $f.Rel) }
  Write-Output ""
  Write-Output "TOTAL files : $totalFiles"
  Write-Output "TOTAL bytes : $(Fmt-Bytes $totalBytes)"
  Write-Output "Nothing was copied, created or hashed (-WhatIf)."
  return
}

# ---- real build --------------------------------------------------------------------------------------------
if ((Test-Path -LiteralPath $dest) -and (@(Get-ChildItem -LiteralPath $dest -Force).Count -gt 0)) {
  Fail "Destination already exists and is not empty: $dest. Nothing is overwritten; choose another DistRoot or remove it yourself."
}
$driveName = ([System.IO.Path]::GetPathRoot((Resolve-Path -LiteralPath (Split-Path $dest -Parent) -ErrorAction SilentlyContinue).Path))
if ($driveName) {
  $drive = Get-PSDrive -Name $driveName.Substring(0, 1) -ErrorAction SilentlyContinue
  if ($drive -and $drive.Free -lt ($totalBytes * 1.1)) { Fail "Not enough free space for $(Fmt-Bytes $totalBytes) at $dest" }
}
New-Item -ItemType Directory -Force -Path $dest | Out-Null

$i = 0
foreach ($f in $sorted) {
  $target = Join-Path $dest $f.Rel
  $dir = Split-Path -Parent $target
  if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
  $srcFile = $f.Full
  if ($f.PSObject.Properties['Variant'] -and $f.Variant) {
    $vOut = Join-Path $DistRoot "_build\pkg-$Kind-$version"
    & (Join-Path $SunMod 'tools\mix\pack_game_data.ps1') -Out $vOut -Archive $f.Variant.Archive -Folders $f.Variant.Folders
    if ($LASTEXITCODE -ne 0) { Fail "pack_game_data.ps1 failed for $($f.Rel)" }
    $srcFile = Join-Path $vOut ($f.Variant.Archive + '.MIX')
  }
  Copy-Item -LiteralPath $srcFile -Destination $target -Force:$false
  $i++
  if (($i % 500) -eq 0) { Write-Host "copied $i / $totalFiles" }
}

# checksum list, from the copies
$utf8 = New-Object System.Text.UTF8Encoding($false)
$sumLines = New-Object System.Collections.Generic.List[string]
foreach ($f in $sorted) {
  $h = (Get-FileHash -LiteralPath (Join-Path $dest $f.Rel) -Algorithm SHA256).Hash.ToLowerInvariant()
  $sumLines.Add("$h *$($f.Rel)")
}
[System.IO.File]::WriteAllLines((Join-Path $dest 'SHA256SUMS.txt'), $sumLines, $utf8)

$count = @(
  "package: $Kind",
  "version: $version",
  "files: $totalFiles",
  "bytes: $totalBytes"
)
[System.IO.File]::WriteAllLines((Join-Path $dest 'FILECOUNT.txt'), $count, $utf8)

$commit = ''
try { $commit = (& git -C $gameRoot rev-parse --short HEAD 2>$null) } catch { $commit = '' }
$info = @(
  "Tiberian Sun Definitive Edition $version ($Kind package)",
  "Built: $((Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))",
  "Game repository commit: $commit",
  "Files: $totalFiles, bytes: $totalBytes (SHA256SUMS.txt lists every file)"
)
if ($Kind -eq 'public') { $info += @("", $man.public_package_notice) }
[System.IO.File]::WriteAllLines((Join-Path $dest 'PACKAGE-INFO.txt'), $info, $utf8)

Write-Host "Built $dest : $totalFiles files, $(Fmt-Bytes $totalBytes)"
