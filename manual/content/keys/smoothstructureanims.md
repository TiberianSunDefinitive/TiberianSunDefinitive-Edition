---
key: SmoothStructureAnims
summary: "Whether smoke, steam, flames and glows fade from each art frame into the next."
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the GPU world view with the Modern HD look. It also makes smoke and flames attached to a moving unit follow its smoothed position, makes the walk frame of a sprite walker (Titan, Wolverine, Juggernaut, Cyborg Reaper, Core Defender) follow the distance moved, lets infantry whose sheet has in-between pictures (`INFFRAMES.INI`) glide between ticks, and blends the radar dish. The art, its timing and the game are unchanged.
