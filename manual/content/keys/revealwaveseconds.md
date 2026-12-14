---
key: RevealWaveSeconds
summary: "How long a radar scan's reveal wave takes to reach the edge of its area, in seconds."
see_also: ["system:superweapons"]
when_omitted:
  kind: value
  value: "1"
---

Read on a radar scan superweapon as a decimal number of seconds, to the millisecond, and held between 0 and 3. A value that is not a plain decimal number, such as one with a sign or an exponent, leaves the earlier value in place. `0` opens the whole scanned disc on the frame the scan lands, as a scan did before the wave existed.

When the scan lands, the length becomes a whole number of game frames at the game speed in force on that frame, and that wave keeps the number if the speed changes while it runs. The frame rates used are 62.5 divided by the speed setting in a campaign or skirmish game and 140 at the fastest setting there; in a network game they are the rates the shared game clock runs at, 60 at the fastest setting, 45 at the next, and 60 divided by the speed setting below that. A network game slowed down for a slow machine therefore shows a longer wave.

[`RevealWaveFrames`](/keys/revealwaveframes/) overrides this key when it is set.
