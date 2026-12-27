---
key: AutoSaveInterval
summary: The frames between automatic saves in a settings file from before AutoSaveMinutes.
see_also: [AutoSaveMinutes]
when_omitted:
  kind: computed
  note: AutoSaveMinutes gives the interval.
---

Read from `[Options]` only where [`AutoSaveMinutes`](/keys/autosaveminutes/) is not written. The figure is turned into minutes at 900 frames each, rounded to the nearest whole one and held within 1 to 60. `0` or below turns automatic saves off, unless the file also writes `AutoSave`.

The game writes `AutoSaveMinutes` with the other options, and from then on this key is ignored.
