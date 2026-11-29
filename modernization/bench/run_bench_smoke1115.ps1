<#
  RETIRED. This was a dated scratch copy of the harness that muted the machine's default audio endpoint and started the game
  on the owner's desktop. It no longer runs. Use the one entry point:

    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind bench -Exe <Game.exe> -Label <name> ...

  (run_bench.ps1 / run_soak.ps1 take -GameDir for a scratch folder; see modernization\bench\README.md.)
#>
Write-Host 'This script is retired: it changed the system audio endpoint and ran the game on the owner''s desktop. Use modernization\bench\run_isolated.ps1.'
exit 98
