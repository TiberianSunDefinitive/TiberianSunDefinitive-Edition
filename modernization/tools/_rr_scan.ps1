param([string[]]$Path = @('C:\Westwood\SUN\rules.ini','C:\Westwood\SUN\firestrm.ini'))
$sec = @{}; $cur = $null
$fi = 0
foreach ($file in $Path) {
 $fi++
 foreach ($l in (Get-Content $file)) {
  $t = $l.Trim()
  if ($t -match '^\[(.+?)\]') { $cur = $Matches[1]; if (-not $sec.ContainsKey($cur)) { $sec[$cur] = [ordered]@{} } ; continue }
  if ($cur -and $t -match '^([^;=]+?)\s*=\s*([^;]*)') {
    $k = $Matches[1].Trim(); $v = $Matches[2].Trim()
    if ($cur -match '^(Vehicle|Infantry|Building|Aircraft)Types$') { $k = "$fi-$k" }
    $sec[$cur][$k] = $v
  }
 }
}
function Get-List($name) { $r = @(); if ($sec.ContainsKey($name)) { foreach ($v in $sec[$name].Values) { $r += $v } }; $r }
$types = @(); foreach ($n in 'VehicleTypes','InfantryTypes','BuildingTypes','AircraftTypes') { foreach ($x in Get-List $n) { $types += [pscustomobject]@{ Kind = $n; Name = $x } } }
foreach ($t in $types) {
  if (-not $sec.ContainsKey($t.Name)) { continue }
  $s = $sec[$t.Name]
  foreach ($slot in 'Primary','Secondary','ElitePrimary','EliteSecondary') {
    if ($s.Contains($slot) -and $sec.ContainsKey($s[$slot])) {
      $w = $sec[$s[$slot]]
      $proj = if ($w.Contains('Projectile')) { $w['Projectile'] } else { '' }
      $p = if ($proj -and $sec.ContainsKey($proj)) { $sec[$proj] } else { @{} }
      $arc = if ($p.Contains('Arcing')) { $p['Arcing'] } else { '' }
      $minr = if ($w.Contains('MinimumRange')) { $w['MinimumRange'] } else { '' }
      if ($minr -ne '' -or ($s.Contains('DeployToFire') -and $s['DeployToFire'] -match '^(yes|true|1)') -or $arc -match '^(yes|true|1)') {
        '{0,-14} {1,-10} {2,-6} {3,-18} Range={4,-6} Min={5,-5} Proj={6} Arcing={7} Speed={8} DeployToFire={9} Deploys={10} Owner={11} Cost={12}' -f $t.Kind,$t.Name,$slot,$s[$slot],$w['Range'],$minr,$proj,$arc,$w['Speed'],$s['DeployToFire'],$s['DeploysInto'],$s['Owner'],$s['Cost']
      }
    }
  }
}
'--- DeployToFire anywhere:'
foreach ($k in $sec.Keys) { if ($sec[$k].Contains('DeployToFire')) { "$k DeployToFire=$($sec[$k]['DeployToFire'])" } }
'--- General Gravity:'
if ($sec.ContainsKey('General')) { $sec['General']['Gravity'] }
