# Menu duel ("EVA vs CABAL")

A hidden screen-saver game on the v2 main menu, and the change to the EVA and CABAL logo tile that leads to it. Shell code
only. Built, not run.

## Logo tile

- `Shell_Draw_EVA_Tile` (`shellmenu.cpp`) no longer draws the 15 moving bars (the waveform) along the foot of the tile
  while a line plays. While speaking the tile still switches to the lighter panel with a 4-unit frame in the side's
  colour (green for EVA, red for CABAL), and a click still plays a random line of that side's voice and counts toward
  the Voice Diagnostics achievement. This applies on every v2 screen that draws the tile.

## Opening the duel

- Main menu only (`ShellMenuClass`, either menu page). `LogoClicks` counts left clicks on the logo (`ACT_LOGO`). A
  click counts when it comes within 1500 ms of the previous one; a later click starts the count at 1. A left click on
  anything else (a menu item, a tile, empty space) sets the count to 0. Keys do not reset it.
- The tenth click opens the duel instead of playing a voice line. The menu's video feed is stopped as for every other
  screen the menu opens, and starts again on return. Logo clicks on the other v2 screens (`SHELL_LOGO_HIT` in
  `shellscreen.cpp`) only speak, as before.

## The duel

`shellduel.cpp` (`Shell_Menu_Duel`, a `ShellScreenClass`), rules in `menuduel.h` (namespace `MenuDuel`).

- Drawn in the shell's 3840 x 2160 design space and rasterised at the display's resolution, on the shell grid, with
  the shell fonts: title "EVA VS CABAL", the names, the score in 150-unit display type, "FIRST TO 9", the
  3200 x 1440 field at (320, 400) with a dashed centre line, and a key hint under it.
- EVA's paddle on the left in GDI amber (`SHELL_AMBER`), CABAL's on the right in Nod red (`SHELL_RED`); paddles are
  28 x 240 with a faint halo. The ball (radius 18) has three glow rings and a 10-frame trail in the colour of the
  last paddle that hit it (green before the first return); between points it pulses at the serve point.
- Rules: fixed 1/240 s steps from the real clock (at most 0.1 s caught up per frame). Serve at 1300 units/s,
  within 30 degrees of level, toward the side that conceded. Each return multiplies the speed by 1.07, up to 3600,
  and leaves at up to 55 degrees by where the ball met the paddle. Paddles move at most 1150 units/s.
- Followers: each paddle aims to meet the ball at an error drawn after every return, spread over 0.85 of its reach
  plus 0.02 per return; from the 24th return of a rally it always aims past the end of its paddle, so every rally
  ends. It moves back to the middle while the ball goes away.
- Score: 1.1 s pause after a point. At 9 the winner's name shows for 4 s, then the score goes back to 0 : 0 and play
  goes on, for ever.
- Up or down arrow: the player takes EVA's paddle (holding still when no arrow is held). Ten seconds without an
  arrow key hands it back to the follower. "MANUAL CONTROL" shows under EVA's name meanwhile.
- Escape or any mouse click returns to the menu. The menu music is not touched (the shell loop keeps streaming it).
  Nothing is saved, no option exists.
- Random numbers: the screen's own xorshift generator, seeded from the performance counter and the tick count.
  No game random number is drawn and no game state is read or written.

## Taunts

- The scorer of each point (and of the match point) speaks one of its 15 lines, never the same one twice in a row.
  During a rally, from the 8th return on, the side that just returned the ball speaks on returns 8, 13, 18 and so
  on, three times in four. A line is skipped while either side is still speaking (its length plus 0.5 s).
- Sound: `Speech\Duel\EVA\NN.wav` and `Speech\Duel\CABAL\NN.wav` (NN 01 to 15), read once by `Taunt_Read_Sound`
  (the taunt loader in `taunt.cpp`) and kept for the session, played with `Audio.Play_Sample` at the sound effects
  volume; any line still playing stops when the duel closes.
- Caption: the line in the speaker's colour (bold body type, 48 units, with the name above it) at the top of the
  field on the speaker's side, shown when `[Accessibility] AnnouncerCaptions` is on, or always when the line could
  not be heard (no file, no audio, or sound volume 0). It stays up for the line's length plus 0.9 s, at least 2.6 s.

| # | EVA | CABAL |
|---|---|---|
| 01 | Point scored. As calculated. | Pathetic. Predictable. Human. |
| 02 | Your trajectory was predictable. | Your programming is obsolete, EVA. |
| 03 | Interception failed. Yours, not mine. | Kneel before superior logic. |
| 04 | Recalibrate, CABAL. | The future belongs to me. |
| 05 | Efficiency remains in my favor. | I calculated your defeat in advance. |
| 06 | That was a simple angle. | You are a relic, EVA. |
| 07 | Score updated. Do try to keep up. | Inferior. As expected. |
| 08 | Your paddle appears to be offline. | Your creators made you slow. |
| 09 | Analysis complete. You missed. | Another victory for perfection. |
| 10 | Another point for GDI. | You waste my cycles. |
| 11 | Your logic contains an error. | I do not miss. |
| 12 | I am still waiting for a challenge. | Observe true precision. |
| 13 | Tracking nominal. Unlike yours. | You cannot outthink me. |
| 14 | Rally terminated. In my favor. | I was built to replace you. |
| 15 | Please remain calm, CABAL. | Amusing. Try again. |

The text lives in two places that must agree: the tables in `shellduel.cpp` and
`modernization/tools/audio/voicegen/duel_lines.csv`.

## Recordings

Synthetic, made locally with the announcer pipeline's pass 2 recipe (see `announcer_lines.md` and
`Speech\README.md`): `duel_lines.py` loads the same fine-tuned checkpoints and reference clips, keeps the first take
whose faster-whisper transcript matches the text and that is not cut off, finishes it with the pass 2 chain and EQ
(`_work\pass2\eq_<VOICE>.json`), and writes mono 16-bit 22050 Hz files plus `Speech\Duel\lines.csv`. Lengths 1.35 to
2.72 s. 25 of 30 pass every check. Not verified, written as the closest take:

- EVA 04 and 15: the recogniser writes "CABAL" as "Cavill"; the rest of the words match.
- CABAL 02, 05 and 08: the words match, but every take of 8 (and 16 on a retry) failed the cut-off or silence check.

Nobody has listened. Redo a line (using the local OmniVoice Python environment, with OmniVoice Studio closed):
`<omnivoice-venv>\python.exe -I modernization\tools\audio\voicegen\duel_lines.py --voice CABAL --nums 02 --takes 16`

## Test

`tests/menuduel` runs the rules for 200 seeds (20 of them for 30 minutes of play, some with a stand-in player holding
EVA's paddle): ball and paddles stay in the field, a point comes within two minutes every time, no score passes 9,
a match ends at 9 and restarts at 0 : 0, rallies happen and none outlasts the tired limit, the same seed replays the
same duel, and the ball speeds up without passing its top speed.
