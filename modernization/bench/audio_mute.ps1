<#
  Audio helper for the test harness (dot-source it). It NEVER sets the system audio endpoint's mute or volume:
  those were what the old version of this file changed, and it left the owner's machine muted when a run was
  interrupted. What remains is

    Get-EndpointMute                    -> the default render endpoint's mute state, READ ONLY
    Get-EndpointState                   -> "muted=0|1 volume=0..1", READ ONLY (isolation.ps1)
    Set-ProcessAudioMute -ProcessIds .. -> mutes ONLY the audio sessions that belong to the given process ids
                                           (IAudioSessionManager2 / ISimpleAudioVolume), read back; returns how
                                           many of those sessions read muted

  run_isolated.ps1 does the per-process mute itself for builds without the [Benchmark] Background key; this file
  is the stand-alone form of the same helper. The implementation is in isolation.ps1 (SunIso.AppMute).
#>
. (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'isolation.ps1')

function Get-EndpointMute { return ((Get-EndpointState) -match 'muted=1') }

function Set-ProcessAudioMute([Parameter(Mandatory = $true)][int[]]$ProcessIds) {
    $m = New-Object SunIso.AppMute
    if (-not $m.Ready()) { throw 'Audio sessions cannot be enumerated here; the per-process mute cannot be confirmed.' }
    return $m.Pass($ProcessIds)
}
