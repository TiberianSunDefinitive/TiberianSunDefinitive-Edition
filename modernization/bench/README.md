# bench: running the game in tests

> Folder roles (one setting, `modernization/paths.json`, read by `paths.ps1` and `tools/sunpaths.py`): `<GAME>` is the installed game (`C:\Westwood\SUN`); `<DEV>` holds `OpenTS-src`, `modernization` and `_worktrees` (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-dev`); `<WORK>` holds `Reference` and generation material (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-work`); `<DIST>` holds packages, backups and archives (`C:\Westwood\SUN-dist`). Read each placeholder as the folder that file names.


Every test that starts the game goes through ONE entry point, `run_isolated.ps1`. Nothing else may start Game.exe.
The owner uses the machine while tests run, so a run must never take the foreground or keyboard focus, capture, clip or
hide the mouse, cover the owner's windows, flash the taskbar, steal a hotkey, or touch the audio endpoint.

    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 `
        -Kind bench -Exe C:\Westwood\_scratch_iso\Game.exe -GameDir C:\Westwood\_scratch_iso\SUN -Label a -Frames 300 -Shots -ShotFrames 120,290

| Kind | Inner script | Notes |
| --- | --- | --- |
| `bench` | `run_bench.ps1` | bench, shots (`-Shots`, `-ShotFrames`, `-ShotViews`), scroll path, profiler (`-IniSet`), checksum |
| `soak` | `OpenTS-src\tools\netsoak\run_soak.ps1` (`-SoakScript` for a worktree's copy) | several copies plus the relay, all on the private desktop |
| `script` | `-Script <path>` (for example `run_viewdiag.ps1`, `run_movie_smoke1117.ps1`) | the script must call `Assert-IsolatedDesktop` first; it receives `-Exe -Label -TimeoutSec` plus your arguments |

Options of `run_isolated.ps1`: `-Exe` (required: decides the audio mode), `-Label`, `-TimeoutSec` (the inner scripts get it
too; the whole run is stopped 120 s later), `-ResultsDir` (default `bench\results`), everything else is passed to the inner script.
It returns the inner script's exit code (the game's, for bench; the compare result, for soak). Special codes: 97 = the run
was stopped because the isolation watcher recorded a violation attributable to the test, 98 = refused, 99 = harness error, 124 = timeout.

## How it is isolated

- `isolation.ps1` (PowerShell with `Add-Type`; no native helper is needed) creates a private desktop with `CreateDesktop`, starts
  the inner script with `CreateProcess` and `STARTUPINFO.lpDesktop` set to it, suspended, puts it in a job object with
  kill-on-close, then resumes it. The game, the soak copies and the relay inherit the desktop and the job. Only the owner's
  desktop receives the owner's input, and nothing on another desktop can cover the owner's screen.
- On every exit path the script posts `WM_CLOSE` to windows of its own processes on its own desktop, ends its own job and
  closes its own desktop. It enumerates only its own desktop and its own job; it never touches another window or process.
- Audio: a build whose exe carries `[Benchmark] Background` (the exe contains the literal `BackgroundWaitSec`) opens no
  audio device. For an older build only the audio sessions of the run's own process ids are muted (`ISimpleAudioVolume`,
  read back, polled until the session appears); the scratch `SUN.INI` also gets zero volumes. If the session mute cannot
  be used the run is refused, and a session of ours that does not read back muted stops the run (exit 98). The session
  mute also runs for a build with the key, in case an inner script launched without `Background=yes` (no `-SPAWN`, or
  a key-off comparison run). `audio_mute.ps1` keeps only the per-process helper and a read-only endpoint query.
- What stops a run and what is only recorded: at start the watcher records the endpoint mute and volume, foreground process
  NAME, cursor position, clip rectangle and cursor visibility, and every 200 ms it also reads, per process of the run, the
  desktop each of its threads is attached to (the record lists pid, name, desktop and how often it was verified). It never
  records a window title. A run is STOPPED (own processes ended, exit 97) when something can be attributed to the test: a
  process of the run is the foreground process, a visible window of the run is on the owner's desktop, a process of the run is
  attached to any desktop but the private one, the audio endpoint's mute or volume changed (kept conservative; changing your
  own volume or mute while a test runs also stops it), the cursor is hidden while any of those holds, or the cursor clip
  rectangle changed. The clip rectangle stays a violation even when another process is in front, because a process on a
  private desktop CAN change the owner's clip rectangle (tested: ClipCursor is not limited to the caller's desktop; it works
  from a private desktop even under job UI limits), so the harness cannot tell it from the owner's own application (a drag, a
  maximised window; the record says whether the rectangle equals the work area or a window of the run). A hidden cursor while
  every process of the run is on the private desktop and another process is in front is only recorded as "owner activity
  (not a violation)" with the foreground process name: a private-desktop process cannot hide the owner's cursor (tested;
  ShowCursor is per thread), the Background key makes no ShowCursor/ClipCursor/SetCapture call, and Windows hides the pointer
  while the owner types (SPI_GETMOUSEVANISH is on). `watch_only.ps1` is the control: the watcher alone, no test, no game.
  The watcher also fails closed: 5 failed samples in a row, no completed sample for 3 s, or a live process of the run whose
  desktop cannot be read 10 times in a row stops the run. After a violation the run's job is ended at once (no grace period).
  Older builds without the Background key call ClipCursor(game window) in `Capture_Mouse` unless windowed, so run them
  only windowed (run_bench and run_ionview force it) and never fullscreen while the owner is present.
  Control (2026-11-28, `results\watch_only_control_20261128.txt`): 10 minutes, no test alive, the owner at work: 17 cursor-hidden
  episodes (240 samples, longest 29 s) in front of T3 Code, the browser, the shell search box and the owner's own Game.exe,
  and no clip change. The per-process desktop reading sees a thread only once it has used user32; a thread attached to a
  desktop that is not ours reads as "access denied" and counts as being off the private desktop.
  Older records (written before 2026-11-28) hold window titles; `redact_titles.ps1` lists and (with -Apply) blanks them.
- Runs use a scratch copy (`-GameDir`; MOVIES01-03.MIX are hard-linked from the install, read only) and the install as
  `-DATADIR`. An exe inside the install folder is refused.

## Tests never reach the owner's Discord (added 2026-11-28)

A private desktop does NOT isolate named pipes: a test game started with the install's `SUN.INI` (`[CnCNet] DiscordStatus=1`)
opened `\\.\pipe\discord-ipc-N` of the owner's real Discord, set and cleared the owner's status, and with invites on
`Register_Launch` (code/discordrpc.cpp) wrote `HKCU\Software\Classes\discord-<app id>` pointing at the scratch exe. The harness
now cuts every run off from Discord, whatever the engine build does. Nothing in it opens, enumerates or talks to Discord or its
pipes; the registry is read by name only.

- Before launch, the inner script forces `[CnCNet] DiscordStatus=0`, `DiscordInvites=0` and `WritePathToRegistry=0` (the last one
  stops `CnCNet_Write_Install_Path` writing `HKCU\SOFTWARE\TiberianSun\InstallPath`) in the `SUN.INI` of the folder it runs, with
  `Set-DiscordOffInIni` (isolation.ps1): one occurrence of each key, nothing else touched, verified by read-back from disk, the
  install's own folder refused. With status off the engine never starts its Discord thread, so no pipe, no registry write.
  `run_bench`, `run_ionview`, `run_viewdiag`, `run_movie_smoke1117`, `run_soak` and `run_frameprof` call it after their last INI
  edit (so an `-IniSet DiscordStatus=1` cannot undo it). A new inner script must do the same.
- `run_isolated.ps1` records each forced INI in `results\<Label>_discord.txt` and writes it into `<Label>_isolation.txt`
  ("discord forced off : yes, in N SUN.INI file(s) ... read back ok"). It refuses `-Kind soak|script` scripts whose text does not
  call `Set-DiscordOffInIni` (exit 98, nothing started), and it stops a run (exit 97) as soon as a process that is not a helper
  (powershell, py, conhost, nvidia-smi, ...) exists in the run's job while no INI has been forced off.
- Registry: the names of the `HKCU\Software\Classes` subkeys called `discord-*` and the value of `HKCU\SOFTWARE\TiberianSun\InstallPath`
  are read before the run and compared every 0.5 s and at the end. A new `discord-*` key is a violation (exit 97). Only a key the
  run created is removed, and only when its launch command points into a folder the run used; any other new key (the owner's own
  Discord registers keys for games it finds, for example Steam games) is reported and left alone. A changed InstallPath is a
  violation and is restored only if it now points into the run's folder.
- After the run the debug logs it wrote (and the result copies `<Label>*.log`) are scanned for `Discord: pipe N opened`
  and for the other Discord status lines (handshake, status sent or cleared, launch command registered). Any of them is a
  violation (exit 97), the line is in the record. With the keys forced off a clean run has none; "no pipe found" is not a hit.
- Not covered by this layer: CnCNet itself (`ConnectAutomatically`, `StayConnected`) is left as the install has it.

## Files

- `run_isolated.ps1`, `isolation.ps1`: the entry point and its library (including the Discord functions above).
- `run_bench.ps1`: bench/shots/profiler inner script (scratch folder, `-Renderer`, `-RenderWidth/-RenderHeight`, `-IniSet`).
- `run_viewdiag.ps1`, `run_movie_smoke1117.ps1`, `OpenTS-src\tools\profile\run_frameprof.ps1`: scripts for `-Kind script`.
- `modernization\tools\keys.py` is retired (it raised the game window and typed into it); `crashcatch.py` and
  `hangwatch.py` refuse to run outside the private desktop or against the install.
- `audio_mute.ps1`: per-process mute helper; never the endpoint.
- `run_bench_smoke111*.ps1`, `run_soak_smoke1118.ps1`: retired stubs (they changed the endpoint mute); they exit 98.
- `compare_bench.ps1`, `viewdiag_*.py`: analysis only; they do not start the game.
- `watch_only.ps1`: control run of the watcher alone (no test, no game). `redact_titles.ps1`: blanks window titles in old records.
