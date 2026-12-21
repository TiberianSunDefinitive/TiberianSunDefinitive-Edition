---
key: AmbientSound
scope: animtype
summary: "Attaches a sound effect from `SOUND.INI` that follows each active animation object of this type."
when_omitted:
  kind: value
  value: "none"
---

When set to a valid `SOUND.INI` entry, each object starts playback on its first eligible active update and tracks the object's position through the shared ambient sound table. Existing trigger-attached or restored entries take precedence and are not overwritten. Stopping an active sound in limbo allows playback to restart on re-entry; finished one-shot samples do not replay.
