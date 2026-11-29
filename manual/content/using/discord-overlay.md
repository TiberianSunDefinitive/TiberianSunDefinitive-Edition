---
title: Discord overlay
summary: The game works with the Discord in-game overlay without linking its SDK, and writes what it detects to the debug log.
category: troubleshooting
source_files:
  - code/overlayhost.cpp
  - code/overlaystate.h
  - code/discordrpc.cpp
  - code/winstub.cpp
  - code/wwmouse.cpp
related:
  - type: using
    id: debug-logging
---

The Discord overlay works by loading its own module into the game process and hooking the swap chain's present call. The game cannot draw it itself. It supports it by presenting in a way the hook accepts and by stepping aside while the overlay has the mouse and keyboard.

## What works

- Both the Direct3D 11 and Direct3D 12 renderers present through a flip-model swap chain with an 8-bit back buffer. The game sets no window display affinity and no layered, topmost or no-activate window style. The borderless fullscreen window and the normal window are both accepted.
- The game reads the keyboard and mouse as window messages and polls held keys with `GetAsyncKeyState`. It registers one hotkey, Ctrl+Alt+Shift+M, which does not collide with the Discord overlay key.
- When the Discord overlay module is loaded and the signals below show the overlay has the input, the game releases the mouse confinement, shows the system pointer, ignores mouse-button and key presses, and stops edge scrolling and hover orders. In a single player or skirmish game it also pauses, the way it does when the window loses focus. In a network game it keeps running. When the overlay closes the game takes the mouse back and plays on.
- When the window loses the application focus, the existing focus handling applies as before and remembers that the mouse was held.
- There is no option for this. With the overlay module not loaded the game does nothing extra.

## What the game can tell

The overlay does not report when it opens unless the game links its SDK, which it does not. The game checks, a few times a second, for these signals:

- the overlay module in the process, by file name only: `DiscordHook64.dll` (or `DiscordHook.dll` for a 32-bit process);
- a window that is not the game's in front while the game believes it is active;
- on a setup with several monitors in fullscreen, the mouse confinement cleared by another program.

It treats the overlay as closed when the confinement returns, the other window goes away, or mouse and key messages reach the game again for two checks in a row.

Known limits:

- On a single monitor, a clip to the whole desktop is the same as no clip, and the overlay, when it keeps focus and only filters input changes none of the signals. The game then cannot tell the overlay is open. The overlay's own input filtering still keeps clicks away from the game, but edge scrolling and the single player pause do not engage.
- Discord's unlocked overlay passes clicks through to the game. The game sees input arriving and counts the overlay as closed.
- Nothing about the overlay is verified by running them with this build. Treat the behavior above as intended, and check the log.

## Discord

Start the game with the Discord app running and Enable in-game overlay on. Discord decides per executable whether to show the overlay, so enable it for `Game.exe` in Discord's game settings.

The rich presence status is separate from the overlay and is switched on the Online page.

## Checking the log

Every run writes a debug log (see [Debug logs and console](/using/debug-logging/)). Lines starting with `Overlay:` record:

- whether the Discord overlay module was found at start-up, and when it loads or unloads later;
- the renderer, window mode, vsync, whether the renderer runs on its own thread, and the swap chain mode;
- each change in the signals, and each time the game decides an overlay has opened or closed.

Lines starting with `Discord:` record the rich presence connection: the pipe opened, the handshake sent, no pipe found, status sent, status cleared, and write failures. They never contain the application ID or any user data.

If the overlay does not appear, a log with `Discord module absent` shows the overlay never loaded into the game. That is a setup problem outside the game: the overlay switched off in Discord, or not enabled for `Game.exe`.
