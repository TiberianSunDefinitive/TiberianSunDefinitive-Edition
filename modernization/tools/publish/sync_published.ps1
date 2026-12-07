<#
.SYNOPSIS
  Publish a release: make ONE new commit on the staging repository's main branch from an engine commit plus the
  project files, after the denial scan; push only with -Push.

.EXAMPLE
  powershell -File sync_published.ps1 -Engine modernization -Subject "Release 26.11.26"
  powershell -File sync_published.ps1 -Engine modernization -Subject "Release 26.11.26" -Push

.NOTES
  The tree of the new commit is: the engine tree at -Engine (byte for byte, the bgfx submodule pointer kept), the
  project files chosen by select_files.py from the modernization folder and the game data (exclude.txt lists what is
  left out), and the files of overlay/ (NOTICE.md, the two licence texts, the credited-projects section of
  THIRD_PARTY_NOTICES.md, the README and .gitignore of the two project folders). denial_scan.py runs on that tree
  before anything is committed; a hit stops the script with no commit.
  The commit is made by the neutral identity. Nothing is ever forced.
#>
param(
    [Parameter(Mandatory = $true)][string]$Engine,
    [Parameter(Mandatory = $true)][string]$Subject,
    [string]$EngineRepo = 'C:/Westwood/SUN-dev/OpenTS-src',
    [string]$Staging = 'C:/Westwood/SUN-dev/dist/_github-staging',
    [string]$Scratch = 'C:/Westwood/SUN-dev/dist/_publish-tree',
    [switch]$Push,
    [switch]$Keep,
    [switch]$CarryMissing
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object Text.UTF8Encoding($false)
$OutputEncoding = New-Object Text.UTF8Encoding($false)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$name = 'Tiberian Sun Definitive Edition'
$mail = 'noreply@localhost'

function Invoke-Git([string]$repo, [string[]]$gitArgs) {
    $out = & git -C $repo -c core.quotepath=false @gitArgs
    if ($LASTEXITCODE -ne 0) { throw "git $($gitArgs -join ' ') failed in $repo" }
    return $out
}

if ($Subject.Length -gt 72 -or $Subject -match "[\r\n]") { throw 'Subject must be one line of at most 72 characters.' }
if ($Subject -match '[Cc]o-[Aa]uthored') { throw 'No attribution in the subject.' }

# 1. the staging repository must be clean, on main, with the right remote
if ((Invoke-Git $Staging @('rev-parse', '--abbrev-ref', 'HEAD')) -ne 'main') { throw 'Staging repository is not on main.' }
if (Invoke-Git $Staging @('status', '--porcelain')) { throw 'Staging repository has uncommitted changes.' }
$head = (Invoke-Git $Staging @('rev-parse', 'HEAD')).Trim()
$engineSha = (Invoke-Git $EngineRepo @('rev-parse', '--verify', "$Engine^{commit}")).Trim()
Write-Host "engine commit $engineSha, staging head $head"

# 2. the engine tree, exact bytes (no end-of-line conversion), as a list of (mode, sha, path)
$entries = @{}
foreach ($line in (Invoke-Git $EngineRepo @('ls-tree', '-r', $engineSha))) {
    $m = [regex]::Match($line, '^(\d+) (\w+) (\w+)\t(.+)$')
    if (-not $m.Success) { throw "unreadable ls-tree line: $line" }
    $entries[$m.Groups[4].Value] = @($m.Groups[1].Value, $m.Groups[2].Value, $m.Groups[3].Value)
}
if ($entries.Keys | Where-Object { ($_ -like 'modernization/*' -and $_ -notlike 'modernization/include/*' -and $_ -notlike 'modernization/src/*') -or $_ -like 'game/*' }) { throw 'The engine tree has unexpected modernization/ or game/ paths; the rule needs review.' }

if (Test-Path $Scratch) { Remove-Item -Recurse -Force $Scratch }
New-Item -ItemType Directory -Force $Scratch | Out-Null
$tar = Join-Path (Split-Path -Parent $Scratch) '_publish-engine.tar'
& git -C $EngineRepo -c core.autocrlf=false archive --format=tar -o $tar $engineSha
if ($LASTEXITCODE -ne 0) { throw 'git archive failed' }
& (Join-Path $env:SystemRoot 'System32/tar.exe') -xf $tar -C $Scratch
if ($LASTEXITCODE -ne 0) { throw 'tar failed' }
Remove-Item -Force $tar

# 3. project files chosen by the rule
$sel = & py -I (Join-Path $here 'select_files.py')
if ($LASTEXITCODE -ne 0) { throw 'select_files.py failed' }
$projectCount = 0
foreach ($row in $sel) {
    $parts = $row -split "`t"
    if ($entries.ContainsKey($parts[0])) { continue }
    $dest = Join-Path $Scratch $parts[0]
    New-Item -ItemType Directory -Force (Split-Path -Parent $dest) | Out-Null
    Copy-Item -LiteralPath $parts[1] -Destination $dest
    $projectCount++
}

# 4. overlay files
$ov = Join-Path $here 'overlay'
Copy-Item (Join-Path $ov 'NOTICE.md') (Join-Path $Scratch 'NOTICE.md')
Copy-Item (Join-Path $ov 'ts-patches.txt') (Join-Path $Scratch 'thirdparty/licenses/ts-patches.txt')
Copy-Item (Join-Path $ov 'vinifera.txt') (Join-Path $Scratch 'thirdparty/licenses/vinifera.txt')
Copy-Item (Join-Path $ov 'modernization_README.md') (Join-Path $Scratch 'modernization/README.md')
Copy-Item (Join-Path $ov 'modernization_gitignore') (Join-Path $Scratch 'modernization/.gitignore')
Copy-Item (Join-Path $ov 'game_README.md') (Join-Path $Scratch 'game/README.md')
$tpn = Join-Path $Scratch 'THIRD_PARTY_NOTICES.md'
$section = [IO.File]::ReadAllBytes((Join-Path $ov 'third_party_section.md'))
$cur = [IO.File]::ReadAllBytes($tpn)
$marker = [Text.Encoding]::UTF8.GetBytes('## Projects credited for ported fixes and protocol support')
$curText = [Text.Encoding]::UTF8.GetString($cur)
if (-not $curText.Contains('## Projects credited for ported fixes and protocol support')) {
    [IO.File]::WriteAllBytes($tpn, [byte[]]($cur + $section))
}

# 5. denial scan on the finished tree
Write-Host 'denial scan ...'
& py -I (Join-Path $here 'denial_scan.py') $Scratch
if ($LASTEXITCODE -ne 0) {
    Write-Host "REFUSED: the denial scan has hits (listed above, by class and file). Nothing was committed. Fix the file or add it to exclude.txt, then run again. The tree is left in $Scratch."
    exit 2
}

# 6. build the new tree in a private index: hash every file without conversion
$idx = Join-Path $Staging '.git/_sync_index'
if (Test-Path $idx) { Remove-Item -Force $idx }
$env:GIT_INDEX_FILE = $idx
try {
    # the engine objects come straight from the engine repository (exact bytes; git archive would apply end-of-line
    # attributes), only the trees and blobs of that one commit
    $engTree = (Invoke-Git $EngineRepo @('rev-parse', "$engineSha^{tree}")).Trim()
    & cmd.exe /c "git -C `"$EngineRepo`" rev-list --objects $engTree | git -C `"$EngineRepo`" pack-objects -q --stdout | git -C `"$Staging`" unpack-objects -q"
    if ($LASTEXITCODE -ne 0) { throw 'copying the engine objects failed' }
    # project and overlay files: everything in the scratch tree that is not an engine path, plus the one edited file
    $files = Get-ChildItem -Recurse -File -Force $Scratch | Where-Object { $_.FullName -notmatch '[\/]\.git[\/]' }
    $all = @($files | ForEach-Object { $_.FullName.Substring($Scratch.Length + 1).Replace('\', '/') } | Sort-Object)
    $rels = @($all | Where-Object { -not $entries.ContainsKey($_) -or $_ -eq 'THIRD_PARTY_NOTICES.md' })
    $abs = @($rels | ForEach-Object { "$Scratch/$_" })
    # the path list goes through a BOM-free file (a pipe from Windows PowerShell 5.1 puts a BOM before the first path)
    $listFile = Join-Path $Staging '.git/_sync_paths.txt'
    [IO.File]::WriteAllText($listFile, (($abs -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($false)))
    $shas = @(& cmd.exe /c "git -C `"$Staging`" hash-object -w --no-filters --stdin-paths < `"$listFile`"")
    if ($LASTEXITCODE -ne 0 -or $shas.Count -ne $rels.Count) { throw 'hash-object failed' }
    $info = New-Object Collections.Generic.List[string]
    for ($i = 0; $i -lt $rels.Count; $i++) {
        $mode = '100644'
        if ($entries.ContainsKey($rels[$i])) { $mode = $entries[$rels[$i]][0] }
        $info.Add("$mode $($shas[$i])`t$($rels[$i])")
    }
    foreach ($k in $entries.Keys) {
        if ($k -ne 'THIRD_PARTY_NOTICES.md') { $info.Add("$($entries[$k][0]) $($entries[$k][2])`t$k") }
    }
    # project files of the previous commit that the rule no longer finds (the source is gone from the game or dev
    # folder): listed always, kept in the tree only with -CarryMissing (a deletion is then a decision, not an accident)
    $excl = @(Get-Content (Join-Path $here 'exclude.txt') | Where-Object { $_ -and -not $_.StartsWith('#') })
    $inNew = @{}
    foreach ($r in $rels) { $inNew[$r] = $true }
    foreach ($k in $entries.Keys) { $inNew[$k] = $true }
    $gone = @()
    foreach ($line in (Invoke-Git $Staging @('ls-tree', '-r', $head))) {
        $m = [regex]::Match($line, '^(\d+) (\w+) (\w+)	(.+)$')
        $pth = $m.Groups[4].Value
        if (($pth -like 'modernization/*' -or $pth -like 'game/*') -and -not $inNew.ContainsKey($pth)) {
            if ($excl | Where-Object { $pth -like $_ }) { continue }
            $gone += $pth
            if ($CarryMissing) { $info.Add("$($m.Groups[1].Value) $($m.Groups[3].Value)`t$pth") }
        }
    }
    if ($gone.Count) {
        Write-Host "project files of the previous commit that the rule no longer selects ($($gone.Count)); $(if ($CarryMissing) { 'kept (-CarryMissing)' } else { 'dropped from the tree' }):"
        $gone | Select-Object -First 40 | ForEach-Object { Write-Host "  $_" }
    }
    $infoFile = Join-Path (Split-Path -Parent $Scratch) '_publish-index.txt'
    [IO.File]::WriteAllText($infoFile, (($info -join "`n") + "`n"), (New-Object Text.UTF8Encoding($false)))
    & cmd.exe /c "git -C `"$Staging`" update-index --index-info < `"$infoFile`""
    if ($LASTEXITCODE -ne 0) { throw 'update-index failed' }
    Remove-Item -Force $infoFile
    $newTree = (Invoke-Git $Staging @('write-tree')).Trim()
} finally {
    Remove-Item Env:GIT_INDEX_FILE -ErrorAction SilentlyContinue
    if (Test-Path $idx) { Remove-Item -Force $idx }
}

# 7. the engine files are the engine's own blobs by construction (THIRD_PARTY_NOTICES.md carries the overlay section)
$have = @{}
foreach ($line in (Invoke-Git $Staging @('ls-tree', '-r', $newTree))) { $m = [regex]::Match($line, '^(\d+) (\w+) (\w+)\t(.+)$'); $have[$m.Groups[4].Value] = $m.Groups[3].Value }
foreach ($k in $entries.Keys) { if (-not $have.ContainsKey($k)) { throw "missing $k" } }

$oldTree = (Invoke-Git $Staging @('rev-parse', 'HEAD^{tree}')).Trim()
Write-Host "files: $($have.Count) in the tree ($projectCount project files from the rule); tree $newTree"
if ($newTree -eq $oldTree) {
    Write-Host 'The tree is identical to the staging head: nothing to commit.'
    if ($Push -and (Invoke-Git $Staging @('rev-list', 'origin/main..HEAD'))) {
        Invoke-Git $Staging @('push', 'origin', 'main') | Out-Null
        Write-Host 'pushed the unpushed commit to origin main (plain push).'
    }
    if (-not $Keep) { Remove-Item -Recurse -Force $Scratch }
    exit 0
}

# 8. ONE commit by the neutral identity, then the working tree follows
$commit = (& git -C $Staging -c "user.name=$name" -c "user.email=$mail" commit-tree $newTree -p $head -m $Subject)
if ($LASTEXITCODE -ne 0) { throw 'commit-tree failed' }
$commit = $commit.Trim()
Invoke-Git $Staging @('update-ref', 'refs/heads/main', $commit, $head) | Out-Null
Invoke-Git $Staging @('reset', '--hard', '-q') | Out-Null
Write-Host "committed ${commit}: $Subject"
Write-Host (Invoke-Git $Staging @('log', '-1', '--format=author %an <%ae> / committer %cn <%ce>'))
if (-not $Keep) { Remove-Item -Recurse -Force $Scratch }

if ($Push) {
    Invoke-Git $Staging @('push', 'origin', 'main') | Out-Null
    Write-Host 'pushed to origin main (plain push).'
} else {
    Write-Host 'Not pushed. Check the commit, then run: git -C <staging> push origin main (or run this script again with -Push after a change).'
}
