---
title: The HD artwork covers build-ups, the Obelisk's visor and the SAM launcher
category: feature
release: 26.12.20
targets:
- type: key
  id: HdArtwork
  effect: changed
- type: system
  id: rendering
  effect: changed
---

With the option "HD artwork" on, a `.TC32` file now also counts for a picture the game loads only when it is needed: a structure's build-up, its demand-loaded body, and demand-loaded animations and overlays.

Two animations have files of their own, used on a structure that has a `.TC32` file itself. `NTOBEL_AHD` holds 36 steps of the light in the Obelisk of Light's visor in place of 12, and `NTSAM_AHD` the launcher of the Nod SAM site. Each is a `.SHP` file with its `.TC32` twin, and `NAOBEL_AHD` and `NASAM_AHD` are the snow versions. Without the SAM launcher's files that site is drawn whole in its original art.

The visual mode Classic 1999 ([`VisualMode`](/commands/visualmode/), `F11`) shows the original art throughout, whatever the option says: bodies, launcher, visor, the Laser Turret, fortified civilian buildings and the full detail when zoomed.

With the option off, no `.TC32` file is read. Turning it off in a running game frees them and shows the original art at once; turning it on reads each file when it is first drawn.
