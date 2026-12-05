# GPU bench

The game draws the world only through the GPU world view. The benchmark has two checks, one for the
simulation and one for the picture.

## Simulation

`[Benchmark] FrameChecksum=yes` in SPAWN.INI logs, per simulated frame of a networked match,
`SIMCRC frame= game= sim= objs= rng=` and, per drawn frame of any match, `FCRC frame= crc= sim= objs= game=`. `game=` and `sim=` fingerprint the simulation;
`NETWORK_SOAK.md` describes them. `crc=` hashes the CPU-composited interface layer only, so it does not
change when the world's shaders do. Checksum mode keeps the render clock on game time and ignores the real
mouse and keyboard, so a repeated match draws the same pixels. A checksum benchmark also presents every frame
it draws; outside it a present is skipped when the last one was less than a display refresh ago, which above
the display's rate would leave the image of an earlier frame in a frame image.

A launch file that starts a campaign mission (`IsSinglePlayer=Yes`) honors `[Settings] Seed=` when it is not zero, so a mission run repeats: the same mission with the same seed gives the same per-frame checksums. Without the key the seed comes from the clock.

## Running it: isolated

The benchmark, the shots, the profiler, the soak and the movie checks start the game, so they run only through
`modernization\bench\run_isolated.ps1`, which the owner of the machine neither sees, hears nor feels:

    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind bench -Exe <Game.exe> -GameDir C:\Westwood\_scratch_iso\SUN -Label a -Frames 300 -Shots -ShotFrames 120,290

- The run happens on a private Windows desktop (`CreateDesktop`, `CreateProcess` with `STARTUPINFO.lpDesktop`) in a job
  object. Windows there get none of the owner's input and cannot cover the owner's screen; on any exit path (timeout,
  Ctrl+C, error) the script closes only its own processes and desktop. `-Kind soak` and `-Kind script` do the same for
  the soak (copies and relay) and for any script that starts the game.
- `[Benchmark] Background=yes` in `SPAWN.INI` (written by `run_bench.ps1` and `run_soak.ps1` when the exe has the key):
  the game never pauses on focus loss, never calls `SetForegroundWindow`, `ClipCursor`, `ShowCursor` or
  `RegisterHotKey`, never sets focus to or captures the mouse for its main window (its own dialogs still move focus
  and capture among themselves, which only matters on the private desktop), answers its own message boxes with the
  Enter choice, ignores real keyboard, mouse and activation, display-change, size and move messages,
  reads the cursor as the middle of its own window, opens no audio device (no DirectSound, no spatial engine, no chat
  speech; movies run on their own timer as on a machine with no sound card), shows its window without activation outside
  the work area, accepts a mission briefing by itself after 1.5 s, gives up a wait for other players or a load after
  `BackgroundWaitSec` (default 90) and leaves when its window is closed (`WM_CLOSE`). Off by default; the simulation does
  not read any of this, so `SIMCRC` is unaffected.
- An exe without the key (an older build) is run with only its own audio sessions muted (per-application volume,
  read back); the system audio endpoint is never changed. `run_isolated.ps1` refuses to run if neither can be confirmed.
- `<label>_isolation.txt` records, sampled every 200 ms, the foreground window, cursor position, clip rectangle, cursor
  visibility, any window of the run on the owner's desktop, and the endpoint mute and volume. A foreground window of the
  run, a clipped or hidden cursor or a changed endpoint is a failure (exit 97).
- Tests run from a scratch folder (`-GameDir`), never from or into the install, which is only read (`-DATADIR`).

## Picture

`code/viewdiag.cpp` takes GPU frame images. These SPAWN.INI `[Benchmark]` keys control it:

| Key | Meaning |
| --- | --- |
| `ShotFrames=60,300` | Game frames that take an image. |
| `ShotViews=40:60,80:90` | Optional view centre cell for each image, in the same order. The camera is then fixed. |
| `ShotDir=path` | Folder for `VIEWDIAG_<n>.BMP` (24-bit, half the frame size unless `ShotFull=yes`). |
| `RevealAll=yes` | Reveals the map at frame 2. |
| `ShotFull=yes` | Writes the images at the back buffer's full size instead of averaging 2 x 2. |
| `ShotBurst=66:10` | Takes an image on each of 10 game frames from frame 66 on, as `BURST_<frame>.BMP` at the back buffer's size. |
| `PauseAt=70` | Opens the in-game menu at that game frame and closes it again as if resumed, to check the frames round a pause. `PAUSE_<frame>.BMP` is taken while it is up. |
| `PauseHold=90` | Passes of the menu's loop it stays up (4 to 5000). |
| `LatTune=a,b,...` | Replaces the ground blend constants for this run, for tuning without a rebuild, in this order: cross-fade band, the bend's first wave number, its octave step, its two shift amplitudes, blotch noise push, blotch noise pixels a wave, solid share, how fast the push grows as a share leaves none or all, tint octave swing, a factor on the tone drifts, fringe strength, how much the fringe comes and goes, its pixels a wave, rough tint swing, then the share of its painted ground that sand, rough, green, crystal and mold ground keep and the two differences between which a family keeps more of it (`GpuGroundLook::BLEND_*`, `LatBlend::DETAIL`). |
| `LatDebug=n` | Ground debug view: 1 the blend field (hue the ground class; dark not open ground, dim a transition piece), 2 each pixel's share of the ground groups as a colour (brown clear, yellow sand, grey rough, green grass, cyan crystal, blue mold; dim where the pixel keeps its own art, dark blue where the blend does not reach), 3 ground class per pixel after the blend, 4 ground shading off, 5 relief off, 6 plain tint off, 7 ground variation off, 8 the classic ground of each pixel, 9 the ground with the largest share of each pixel (8 and 9 in the colours of 2, for measuring shapes). |

`run_isolated.ps1 -Kind bench -Label A -Shots` (or `-ShotFrames`, `-ShotViews`; `run_bench.ps1` is its inner script) starts a match with these keys
and keeps the images in `modernization\bench\results\A_shots`. `tools\gpubench\compare_shots.py` compares
two image folders, or a folder against a stored reference set, and reports per image the share of differing
pixels, the mean and largest channel difference, the PSNR and the box around the differences. It exits 1
when an image is missing, has another size, or exceeds the thresholds.

    py -I tools\gpubench\compare_shots.py runA_shots runB_shots
    py -I tools\gpubench\compare_shots.py runB_shots --store reference\terrace
    py -I tools\gpubench\compare_shots.py runC_shots --reference reference\terrace --pixels 0.01

A shader change is checked by running the same match before and after and comparing the two folders; the
reported box shows where the picture moved. Hardware and driver differences change GPU output, so a
stored reference set is valid only for the machine that made it.
