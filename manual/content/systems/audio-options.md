---
title: Audio options and voices
summary: "Adjust music, unit replies and announcer volume, choose playlist tracks and control ambient sounds and radio effects."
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

Open **Options > Audio** and choose **Mixer & Music** or **Ambience & Acoustics**. The game saves these settings in the `[Audio]` section of `SUN.INI`. The switches below are on by default unless noted.

## Hearing a change

Letting go of a slider, clicking its bar or resting the wheel plays that slider's own sound once at the new level, and the filled part of the slider thickens with the sound. Nothing plays at level 0. **Music** plays no sample: the music itself follows the slider.

These switches play a short sample: **Acoustic reverb**, **Radio voice filter**, **Spatial command voices**, **Headphone crossfeed** and **Blast concussion** in their new state, and **Destruction and impact foley**, **Building select sounds**, **Extended unit voices**, **New announcer lines** and **Idle chatter** when switched on. Changing **Mix preset** plays a shot and a blast. **Ambient sounds**, **Dynamic music**, **Fade between tracks**, **Ion storm interference** and **Diegetic UI audio** play nothing, as a short sample cannot show what they do. A sample whose recording is not installed is skipped.

## Mixer & Music

### Master mix

**Music** (`ScoreVolume`) sets the soundtrack volume in menus and matches. **Effects** (`SoundVolume`) controls game sounds and unit replies to orders. **Announcer** (`VoiceVolume`) controls EVA and CABAL.

**Mix preset** (`AudioMixPreset`) adjusts reverb, ambience and dynamic range. Choose Standard (`0`, the default), Cinematic (`1`), Competitive (`2`) or Headphones (`3`).

### Voices

- **New announcer lines** (`ExtendedAnnouncer`) lets EVA and CABAL speak lines for events that had only a text message or a generic line. A line without a file stays silent. It also lets four original recordings the game never spoke play at their events. These include "You have resigned." and "Player has resigned." on a surrender, "Base defenses offline." when low power switches off a base defense, and "Tiberium lifeform detected." when a visceroid comes into view outside the campaign. With the row off, the game speaks only its original lines at their original events. The announcers do not announce an enemy's capture of a tech structure. They still announce the loss of your own structure to a capture.
- **Duck for announcer** (`AnnouncerDuck`, default off) sets how much quieter music and effects get while EVA or CABAL speaks or a video message plays.
- **Extended unit voices** (`ExtendedUnitVoices`) lets infantry, civilians and many vehicles answer orders in a choice of voices, and lets the player's own units call out sightings, hits, kills, friendly fire, a fallen comrade, crushes, promotions and leaving the factory. Each unit keeps one voice for life, either the original voice or a recorded one, and only units the player can see speak. The lines are listed in `CHATTER.INI` and played from the `Chatter` folder. A line without a file is skipped.
- **Idle chatter** (`IdleChatter`) lets idle infantry and civilians on screen talk now and then, alone or in short exchanges with the units next to them, and lets civilians panic when fighting comes close. **Chatter level** (`ChatterVolume`, 0 to 1, 1 without the key) sets the level of call-outs and idle lines. With both toggles off, units speak only their original lines.

### Music

Click or drag across the waveform to seek through a track. The line follows changes in music volume. A vertical line scans across the waveform as the track plays. The brighter section shows how much has played. Use the play button or `Space` to pause and resume.

Select **Edit playlist** in the **Music** header to move the player into the playlist. Select a track to preview it. Use its switch to include it in playback. **Enable shown** turns all tracks matching the current filter on or off, including those outside the visible rows. Choose **All** to change the entire playlist.

The switches also cover the music of the menu, the mission map, the score screen, the ion storm, the loadout screen and the credits. If a menu theme is off, the menu plays the next one that is on: Renegade, then Firestorm, then Tiberian Sun. With all three off, the menu is silent. Previewing a track in the playlist plays it even if its switch is off.

The buttons, playback status and selected tracks use the menu highlight color. The waveform is red with no faction selected, blue for GDI and amber for Nod. **Reduce flashes** set to **Reduced** keeps the waveform still.

Repeat cycles through all tracks (the default), one track and off. With repeat off, music stops after the last track. The player saves shuffle and repeat as `IsScoreShuffle` and `ScoreRepeatMode` (0 off, 1 all tracks, 2 one track).

**Enhance classic music** (`ClassicMusicEnhance`) applies real-time stereo widening, upper-octave harmonic air, low-end warmth, anti-imaging filtering, and loudness matching to classic mono or 22 kHz music tracks such as the original Tiberian Sun and Firestorm scores. Choose Off (`0`), Subtle (`1`, the default) or Rich (`2`). Full-rate 44.1 kHz stereo tracks bypass this stage untouched, even during crossfades.
**Dynamic music** (`DynamicMusic`, default off) lets the soundtrack adapt to sustained battlefield intensity, crossfading from calm tracks into combat tracks during prolonged fighting.
**Fade between tracks** (`IsScoreFade`) blends the end of one track into the next.

### Effects mix

Use **Weapons**, **Explosions and impacts** and **Other effects** to adjust individual groups of sounds.

- **Income tick** (`EffectsIncome`, 40 percent without the key) adjusts the money counter in steps of 5 percent. Set it to 0 to silence the counter.
- **Destruction and impact foley** (`FoleyDestruction`, default on) adds building collapse debris, vehicle hull buckling, aircraft spiral whines, surface-specific hit impacts, turret servos, shell brass, and smoldering wreck fire loops.

## Ambience & Acoustics

### Ambient layer

**Ambient sounds** (`IsAmbient`) is on by default. With Ambient sounds on, the terrain the player has uncovered makes quiet positional sound. Sources include water at shores, rivers, open water and water caves, waterfalls, Tiberium fields, veins, blossom trees and flora, swamp goop, crystal and blue mold ground, day/night tree groves, snow-theater ice sheets and desert sand expanses. When zoomed in past `1.1x`, Tiberium fields add Geiger scintillation, swamp and mold add toxic chemical radiation, and long daytime shores add coastal gulls. Nothing is heard from under the shroud. The **Environment** slider (`AmbientEnvironment`, 0.75 without the key) sets its level, and the `Env*` keys in `[Ambience]` of `SPATIAL.INI` tune the voice counts, levels and grid.

In a theater with [undergrowth](/formats/theater-control/#undergrowth) the plants that Tiberium has changed are heard as flora too, and one it is still changing is silent. A plant that infantry walk through counts for a quarter of a tree. The falls and springs of [mountains](/formats/theater-control/#mountain-blocks) sound like waterfalls, swamp pools like a swamp, and a creek like a quarter of a river.

### Acoustics

- **Acoustic reverb** (`AcousticReverb`, default on) enables distance-weighted biome-adaptive outdoor reflections (temperate, snow, desert, and cave echo blend).
- **Blast concussion** (`SuperweaponConcussion`, default on) lets superweapon detonations and major collapses trigger a brief low-frequency shockwave and pressure dip.
- **Headphone crossfeed** (`HeadphoneCrossfeed`, default off) blends a little of each channel into the opposite ear. The **Headphones** preset keeps crossfeed on. Switching to another preset restores your previous setting.

### Radio

- **Radio voice filter** (`RadioVoiceFilter`, default on) applies subtle cockpit and helmet radio coloration to armored vehicles, aircraft, cyborgs, and armored infantry.
- **Spatial command voices** (`SpatialCommandVoices`, default on) lightly pans unit order acknowledgements toward the unit's position on screen.

**Ion storm interference** (`IonStormInterference`) makes unit voices, chatter, EVA and music sound like a failing radio during a storm. You hear static, brief dropouts and garbled voices. Each lightning strike adds a crackle. **Reduce flashes** has no effect on the sound. Leaving a match restores the menu sound mix, clearing the interference, weather muffling and ambient volume changes.

### Interface

- **Building select sounds** (`BuildingSelectSounds`) plays a short, quiet sound when you select one of your structures. `BUILDSEL.INI` maps the sounds by structure. A box-selected group plays once.
- **Diegetic UI audio** (`DiegeticUiAudio`, default on) plays subtle holotable hum, sweep, tab, queue, zoom, radar scan, beacon, alert, and chat cues on the dedicated UI bus.
