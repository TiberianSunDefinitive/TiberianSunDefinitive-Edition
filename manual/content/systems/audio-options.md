---
title: Audio options and voices
summary: "The Audio options page and the sound layers it switches: unit voices and chatter, structure select sounds, announcer lines, ambient sound, ion storm interference and the music player."
category: audio-speech
keys: []
related:
  - type: system
    id: ion-storms
  - type: system
    id: v2-shell
  - type: system
    id: chat
---

The Audio page of the options screen holds the sound levels, the effects mix, the voices group, the music player and the ambient layer. Its settings are kept in the `[Audio]` section of `SUN.INI`. Each row below is on unless noted.

## Voices

- **Extended unit voices** (`ExtendedUnitVoices`) lets infantry, civilians and many vehicles answer orders in a choice of voices, and lets the player's own units call out sightings, hits, kills, friendly fire, a fallen comrade, crushes, promotions and leaving the factory. Each unit keeps one voice for life, either the original voice or a recorded one, and only units the player can see speak. The lines are listed in `CHATTER.INI` and played from the `Chatter` folder; a line without a file is skipped.
- **Idle chatter** (`IdleChatter`) lets idle infantry and civilians on screen talk now and then, alone or in short exchanges with the units next to them, and lets civilians panic when fighting comes close. **Chatter level** (`ChatterVolume`, 0 to 1, 1 without the key) sets the level of call-outs and idle lines. With both toggles off, units speak only their original lines.
- **Building select sounds** (`BuildingSelectSounds`) plays a short, quiet sound that tells you what an own structure is when you select it. `BUILDSEL.INI` maps the sounds by structure. A box-selected group plays once.
- **New announcer lines** (`ExtendedAnnouncer`) lets EVA and CABAL speak lines for events that had only a text message or a generic line. A line without a file stays silent. It also lets four original recordings the game never spoke play at their events: "You have resigned." and "Player has resigned." on a surrender, "Base defenses offline." when low power switches off a base defense, and "Tiberium lifeform detected." when a visceroid comes into view outside the campaign. With the row off, the game speaks only its original lines at their original events. The announcers do not announce an enemy's capture of a tech structure; losing your own structure to a capture is announced as before.

## Ambient layer

**Ambient sounds** (`IsAmbient`) is on by default. With Ambient sounds on, the terrain the player has uncovered makes quiet positional sound: water at shores, rivers, open water and water caves, waterfalls, Tiberium fields, veins, blossom trees and flora, swamp goop, crystal and blue mold ground, day/night tree groves, snow-theater ice sheets and desert sand expanses. When zoomed in past `1.1x`, Tiberium fields add Geiger scintillation, swamp and mold add toxic chemical radiation, and long daytime shores add coastal gulls. Nothing is heard from under the shroud. The **Environment** slider (`AmbientEnvironment`, 0.75 without the key) sets its level, and the `Env*` keys in `[Ambience]` of `SPATIAL.INI` tune the voice counts, levels and grid.

## Ion storm interference

While an ion storm rages, unit voices, unit chatter, EVA and the music are heard as through a failing radio: a narrow band, static, short dropouts and, for voices, moments of garbled sound. Each lightning strike adds a crackle. The **Ion storm interference** row (`IonStormInterference`) switches it, and the Accessibility option Reduce flashes does not affect it. Leaving a match by any route returns the sound to its menu state, so the interference, weather muffling and the ambient master level do not carry into the score, debrief and map screens.

## Money counter and music

The **Income tick** slider (`EffectsIncome`, 40 percent without the key) scales the sound the money counter makes when credits go up or down, in steps of 5 percent; 0 silences it. The music player has a shuffle button and a repeat button beside its transport controls. Repeat cycles through all tracks (the default), one track and off; with repeat off the music stops after the last track of the playlist. Both settings are kept as `IsScoreShuffle` and `ScoreRepeatMode` (0 off, 1 all tracks, 2 one track).
