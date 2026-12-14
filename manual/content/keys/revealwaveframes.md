---
key: RevealWaveFrames
summary: "A fixed number of game frames for a radar scan's reveal wave, in place of its length in seconds."
see_also: ["system:superweapons"]
when_omitted:
  kind: computed
  note: "The wave's frames come from RevealWaveSeconds at the game speed in force when the scan lands."
---

Read on a radar scan superweapon as 0 to 300; a larger value reads as 300 and a negative value as not set. A set value replaces [`RevealWaveSeconds`](/keys/revealwaveseconds/), so the wave's time on screen follows the game speed. `0` opens the whole scanned disc on the frame the scan lands.
