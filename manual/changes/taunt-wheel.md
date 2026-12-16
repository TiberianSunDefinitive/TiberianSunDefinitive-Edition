---
title: Pick a taunt from an arch on the command bar, in one gesture or two clicks
category: feature
release: 26.12.17
targets:
- type: command
  id: TauntMenu
  effect: changed
- type: system
  id: chat
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

The taunt list is replaced by an arch that stands on the command bar over the Taunts button and shares the bar's outline. Every taunt of your side is on it in two rows, each with an icon and a short label, in the order of `Taunts\TAUNTS.INI`; the rows part where one category (mock, demand, threat, gloat) ends and the next begins. The middle shows the voice (EVA or CABAL), the category and the full words of the line you point at.

Press the Taunts button and hold it: move up to a line and let go, and it is sent; let go on the bar to send nothing. A short click on the button leaves the arch open: click a line to send it, or click anywhere else to close it. The Taunt Menu command (`TauntMenu`, Ctrl+T unless the keyboard file says otherwise) opens the same arch: hold the key, point and let go of it, or tap the key and click. The keys 1 to 9 and 0 send the first ten lines while the arch is open, and `Taunt1` to `Taunt8` work as before. A right click or Escape closes it without sending.

A press only becomes a hold once the pointer has moved a few pixels, so a press that does not move picks nothing. During the five seconds between taunts the lines are greyed and the middle counts down; picking one then gives the scold sound and sends nothing. The switch that mutes other players' taunts sits in the middle. The arch is drawn on the HUD's popup plate and follows `HudPopupBackground`. It closes without sending when the match ends, another panel or the options open, or the window loses focus.

A `Taunts\TAUNTS.INI` entry may carry a short label and an icon after the words, `n=category,file,words|label|icon` (`4=threat,E04.wav,Your defeat is at hand.|Defeat|skull`). An entry without a label shows the first words of the line, and one without an icon, or with a name the game does not know, shows a speech bubble. Neither is part of the table's fingerprint, so machines with and without them still match.
