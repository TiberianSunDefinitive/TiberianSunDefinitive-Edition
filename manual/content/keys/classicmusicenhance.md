---
key: ClassicMusicEnhance
summary: Controls real-time audio enhancement for classic mono and low-rate music tracks.
see_also: ["system:audio-options"]
when_omitted:
  kind: value
  value: "1"
---

Local `[Audio]` setting in `SUN.INI` clamped to `0` (`Off`), `1` (`Subtle`), or `2` (`Rich`). Applies gentle low-shelf warmth, ADPCM de-grit filtering, and subtle stereo width to mono or `<= 24 kHz` classic music streams while leaving modern stereo tracks unchanged.
