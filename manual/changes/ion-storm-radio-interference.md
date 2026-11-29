---
title: Add ion storm interference to unit voices, EVA and the music
category: feature
release: 0.2.11
targets:
- type: system
  id: audio-options
  effect: changed
---

While an ion storm rages, unit voice responses, unit chatter, EVA and the music are heard as through a failing radio: a narrow band, static, short dropouts and, for voices, moments of garbled sound. The effect builds and fades with the storm, and each lightning strike adds a crackle. Accessibility "Reduce flashes" no longer turns it off, since it is not a visual effect. Buildings, civilians, taunts and the sounds of the battlefield are untouched, and the music keeps its place in the track. The Audio page row "Ion storm interference" switches it; `IonStormInterference` in the `[Audio]` section of `SUN.INI` stores it, and without the key it is on.
