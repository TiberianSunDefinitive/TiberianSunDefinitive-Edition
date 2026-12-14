---
title: Discord overlay
summary: The game works with the Discord in-game overlay without linking its SDK, and writes what it detects to the debug log.
category: troubleshooting
source_files:
  - code/overlayhost.cpp
  - code/overlayhost.h
  - code/overlaystate.h
  - code/discordrpc.cpp
  - code/winstub.cpp
  - code/wwmouse.cpp
related:
  - type: using
    id: debug-logging
---

The Discord overlay works either by injecting its hook module (`DiscordHook64.dll` / `DiscordHook.dll`) into `Game.exe` or as an out-of-process overlay window (Discord's newer overlay v3). `Game.exe` itself links no Discord SDK (optional Discord Social SDK features run in the separate `Discord/discord-bridge.exe` companion process): the game keeps presenting smoothly while idle or paused, steps aside while the overlay has input, and avoids suspending audio when focus moves to Discord's out-of-process overlay window.

## What works

- Both the Direct3D 11 and Direct3D 12 renderers present through a flip-model swap chain with an 8-bit back buffer. The game sets no window display affinity and no layered, topmost or no-activate window style. The borderless fullscreen window and the normal window are both accepted.
- When `DiscordHook64.dll` (or `DiscordHook.dll`) is loaded, the game maintains keepalive presents while paused, playing cutscenes, showing modal dialogs, or sitting in idle menus so the hook receives regular frame boundaries. Even before an injected hook module is detected, periodic keepalive presents run (`Keepalive_Present_Due`) whenever Discord status is enabled and the game window is in the foreground so DXGI hooks do not starve on static menus.
- The game reads the keyboard and mouse as window messages and also polls held keys with `GetAsyncKeyState`. While an overlay is active, it releases mouse confinement, stops `Capture_Mouse` and `SetCursor` from reclaiming the pointer, suppresses game mouse-button, scroll-wheel, right-click, `Down` held-key checks, menu clicks/drags, and cutscene skip keys, and stops edge scrolling. In a single player or skirmish game (and single-player cutscenes) it also pauses; in a network game or multiplayer menu lobby it keeps running.
- When focus moves to a visible, topmost Discord out-of-process overlay window (`Discord.exe`, `DiscordPTB.exe`, `DiscordCanary.exe`, `DiscordDevelopment.exe`, or `DiscordOverlayHost.exe`, or any child control owned by one) overlapping the game window, the game hands off input without suspending sound or music, keeps lobby/menu state live, and resumes control cleanly when the overlay closes.
- When the window loses application focus to any other program, the existing focus handling suspends audio and releases the mouse as before.
- There is no option for this. With neither a loaded overlay module nor an active Discord overlay window, the game does nothing extra.

## What the game can tell

The overlay does not report when it opens unless the game links its SDK, which it does not. The game checks, a few times a second, for these signals:

- an injected overlay module in the process, by file name only: `DiscordHook64.dll` (or `DiscordHook.dll` for a 32-bit process);
- a visible, topmost window overlapping the game owned by `Discord.exe` (or `DiscordPTB.exe`, `DiscordCanary.exe`, `DiscordDevelopment.exe`) taking foreground focus (out-of-process overlay v3);
- a window that is not the game's in front while the game believes it is active;
- on a setup with several monitors in fullscreen, the mouse confinement cleared by another program.

It treats a legacy overlay as closed when the confinement returns, the other window goes away, or mouse and key messages reach the game again for two checks in a row, and ends an out-of-process hand-off as soon as focus returns to the game window.

Known limits:

- On a single monitor, a clip to the whole desktop is the same as no clip, and the overlay, when it keeps focus and only filters input changes none of the signals. The game then cannot tell the overlay is open. The overlay's own input filtering still keeps clicks away from the game, but edge scrolling and the single player pause do not engage.
- Discord's unlocked overlay passes clicks through to the game. The game sees input arriving and counts the overlay as closed.
- Nothing about the overlay is verified by running it with this build; tests never connect to Discord. Treat the behavior above as intended, and check the log.

## Discord

Discord decides whether its overlay appears over a program; the game cannot switch it on. Discord shows it only over a program it counts as a game, with the overlay on in its settings:

1. Use the Discord desktop app, not the browser. In User Settings, Game Overlay, turn on Enable in-game overlay and note the overlay key (Shift+` by default).
2. Start the game. In User Settings, Registered Games (under Activity Settings), the game should show as playing. If Discord says no game is detected, choose Add it! and pick the running `Game.exe`.
3. In that entry, turn the overlay switch on.
4. In a skirmish, press the overlay key.
5. If nothing appears: check **Options -> Interface -> DISCORD** for an `OVERLAY BLOCKED: Windows compatibility mode (...)` banner — Windows compatibility shims (`RUNASADMIN`, `16BITCOLOR`, `256COLOR`, `640X480`, `8And16BitTimedPriSync`, or legacy OS version modes such as `WIN95`/`WINXP`) prevent Discord's overlay from attaching and should be cleared under `Game.exe` **Properties -> Compatibility**; run the game and Discord at the same privilege level (not one of them as administrator); try with Fullscreen off on the Video page, and with `Renderer=1` (Direct3D 11) under `[Video]` in `SUN.INI`; switch Discord status off (Interface page, DISCORD) and restart the game, to rule the status connection out.

The overlay does not depend on CnCNet, an online lobby or the rich presence status: it is Discord's own, over the whole game, from the main menu to a campaign mission. The rich presence status is separate from it and is switched with the Discord status row on the Interface page of the options, in the menus and during a match.

## Checking the log

Every run writes a debug log (see [Debug logs and console](/using/debug-logging/)). Lines starting with `Overlay:` record:

- whether the Discord overlay module was found at start-up, and when it loads or unloads later;
- the renderer, window mode, vsync, whether the renderer runs on its own thread, and the swap chain mode;
- each change in the signals, and each time the game decides an overlay has opened or closed.

Lines starting with `Discord:` record the rich presence connection: the pipe opened, the handshake sent, no pipe found, status sent, status cleared, and write failures. They never contain the application ID or any user data. `Game.exe` opens this pipe itself even when the Discord bridge (`Discord/discord-bridge.exe`) is installed, because Discord learns the game's process from it; in a run with Discord open and the status switch on, a missing `Discord: pipe N opened` line means Discord was not told the game is running.

`Discord module absent` is normal with Discord's newer overlay, which loads nothing into the game. When that overlay opens over the game and takes the focus, the log shows `Overlay: signals changed (... oop discord: yes)` and `Overlay: overlay appears open`. A run where the overlay key was pressed and neither line appears means Discord drew nothing over the game: a Discord setting, as in the steps above.
