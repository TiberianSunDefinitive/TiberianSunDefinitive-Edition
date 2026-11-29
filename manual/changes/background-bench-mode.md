---
title: Add a background mode for unattended test runs
category: internal
release: 26.11.19
targets: []
---

A benchmark or soak launch can set `[Benchmark] Background=yes` in `SPAWN.INI` to run as a good background citizen. The game then never pauses on focus loss, never asks for the foreground, the cursor clip or a global hotkey, never captures the mouse, answers its own message boxes with the Enter choice, ignores real keyboard, mouse, activation, display-change, size and move messages, opens no audio device at all (the game runs as it does on a machine with no sound card, and movies play on their own timer), shows its window without activating it and outside the work area, and leaves when its window is closed. A mission briefing is accepted by itself after a short hold, a wait for other players or for a load ends after `BackgroundWaitSec` (default 90), and a crash writes its report and ends without a dialog. The simulation does not read any of it, so `SIMCRC` is unchanged.

Nothing changes for players: the key is off unless a launch file sets it, and the test harness (`modernization\bench\run_isolated.ps1`) is what writes it.
