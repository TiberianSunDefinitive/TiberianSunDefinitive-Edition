---
title: The Devil's Tongue's crusher rollers turn and show what they grind
category: feature
release: 26.12.20
targets:
- type: system
  id: rendering
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

The two grooved drums at the nose of the Devil's Tongue turn: slowly while it drives, faster while it digs in or breaks out of the ground, and fastest while they bite. They take a few tenths of a second to spin up and down, and stand still at rest and while the game is paused. They need "Smooth animation"; without it, and in the Classic view, the original model is drawn.

In the GPU world view the bite shows at the nose, on the side the target is. Vehicles, cyborgs and metal structures throw a short spray of sparks up and back over the drum, with a small warm glow. Concrete structures give a little dust, a few dark clods and the odd spark; wood and sandbags give dust and clods only. Infantry show nothing beyond their usual death. On metal and masonry the nose shudders by less than a pixel.

The flash, impact sparks, scorch and muzzle flash of an ordinary shot are left out for these bites, since one lands every seven frames. `[Video] ImpactSparks=` also sets these sparks: `Off` leaves out sparks and glow, `Strong` throws more. Only what is drawn changes; saves, replays and multiplayer checksums are unchanged.
