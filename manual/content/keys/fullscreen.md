---
key: Fullscreen
summary: Whether the game covers the whole screen instead of running in a resizable window.
when_omitted:
  kind: value
  value: "yes"
---

A full-screen game opens a borderless window the size of the desktop. A windowed game opens an ordinary framed window that can be moved, resized, and maximized. Neither one changes the desktop's own resolution: the game always renders at [`ScreenWidth`](/keys/screenwidth/) by [`ScreenHeight`](/keys/screenheight/) and that picture is scaled into whichever window it has, so alt-tabbing away and back does not disturb the rest of the desktop.

The main menu, mission selection, campaign and skirmish score screens, and campaign map selection temporarily render at 640 by 400 — the size of the title art — whenever the play resolution is larger. That frame is scaled into the window the same way, so those screens fill the window while play still uses the configured resolution.

This setting is read before the window is created, well before the rest of `SUN.INI`, and it is written back whenever the game saves its options.

The [`-WIN`](/using/command-line/windowed/) command line option asks for a window regardless of what this setting says. It applies to that run only and is never written back, so a launcher can offer a window without disturbing the player's own preference.

[`WindowWidth`](/keys/windowwidth/) and [`WindowHeight`](/keys/windowheight/) size the window when this setting is off. They are ignored while the game is full screen.
