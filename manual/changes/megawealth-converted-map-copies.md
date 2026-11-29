---
title: Megawealth keeps converted copies of every map
category: feature
release: 0.2.0
targets:
- type: system
  id: tiberium
  effect: changed
---

When the skirmish setup or the LAN or CnCNet lobby opens, every multiplayer map that has no current Megawealth version gets one. The maps load one by one on the loading screen, and Esc stops the batch between maps. The rest are made the next time. When every map is current, nothing happens.

Each converted map is saved in `Cache\ModeMaps\MEGAWEALTH\` as `<MAP>_<key>.map`, a map file named `<name> (Megawealth)` that can be opened or copied, together with `<MAP>_<key>.pvw`, its preview. The key changes when the map file, the conversion or the mode's rule files change, so an edited map is converted again. While Megawealth is selected, the skirmish setup, the lobbies and the loading screen show the converted preview: spikes where the Tiberium trees stood and no Tiberium. Generated maps are not in the batch. They are converted when their match loads, as before.

Matches never read these files. Every machine still converts the map it loads, so a missing or outdated copy cannot affect a match.
