---
title: Taunt the other players in skirmish and network games
category: feature
release: 0.2.0
targets:
- type: system
  id: chat
  effect: changed
- type: format
  id: keyboard-ini
  effect: changed
---

Taunts are real voice lines: EVA for a GDI player and CABAL for a Nod player. Eight commands, `Taunt1` to `Taunt8` in the keyboard file, send the first eight lines of the sender's side, and every player in the match hears the recording at the sound effects volume and sees the transcript in the message list, in the sender's colour, as `[EVA] words` or `[CABAL] words`. They take F5 to F10 and F12 unless the keyboard file gives those keys or commands to something else; the seventh starts unbound, because F11 switches the visual mode. A key bound to a taunt sends it even in a network game where that function key would otherwise open a line to one player. Taunts work in skirmish and network games, never in the campaign, and an observer cannot send one. A player can send one taunt every five seconds. `Taunts=no` under `[Options]` in `SUN.INI` hides and silences other players' taunts.

The lines are listed in `Taunts\TAUNTS.INI`, a `[GDI]` and a `[NOD]` section of `n=category,file,text` entries (categories: gloat, mock, threat, demand), with the recordings beside it as 16 bit 22050 Hz mono WAV files taken from the EVA and CABAL voice sets. GDI has ten lines and Nod twelve, such as "Your defeat is at hand." and "You make this easy, fleshbag."; more can be added, up to 255 a side, and the taunt menu reaches those past the eighth. A taunt's number is its place in the list, so every machine in a match should carry the same folder. To catch a mismatch the event carries a fingerprint of the sender's table: a machine whose table differs shows only `[EVA] voice taunt` and plays nothing, and a machine that lacks one recording shows the words without sound.

A taunt travels as one new game event that carries its number and that fingerprint, so every machine shows and plays it on the same frame and a recording plays it back. It is not part of the sync checksum, since it changes nothing in the simulation. The menus can play a random line of a side's whole set locally, for the EVA and CABAL logos.
