---
key: LowPowerInterference
scope: client-settings
label: 'Low-power interference'
summary: Enables CRT scanlines, static glitch bars, and low-frequency hum during low power.
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` (default `yes`), and matches the "Low-power interference" toggle on the Video options page. When enabled and the player's base is short of power during active play (and the player is not an observer), it overlays subtle CRT scanlines, a rolling dark band, and horizontal static glitch bars across the tactical view (scaled down by Reduce flashes), and plays a synthesized low 60/120 Hz electrical hum while holding background music.

When omitted, `LowPowerInterference` defaults to `yes`, keeping low-power screen interference and audio hum active whenever base drain exceeds power output. Setting `LowPowerInterference=no` disables both the visual interference overlay and the synthesized low-power hum without affecting the radar offline state or low-power building rules.
