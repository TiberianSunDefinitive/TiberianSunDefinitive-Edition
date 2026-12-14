---
title: A structure's own lamps and flame light the structure itself
category: fix
release: 26.12.15
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, the Tiberium Refinery's stack flame now lights the upper part of the refinery around the stack,
not only the ground behind it. The same holds for the lights in a structure's animations and on its fixtures: the
power plants' tower lamps, the Hand of Nod's antenna, the refinery's top lights, the Light Tower's marker lamps, the
Nod War Factory's roof vents and a light post's lamp panels light their own structure near the lamp. The light falls
off from where the lamp or flame is drawn, faces turned toward it take more and faces turned away less, and it stays a
partial light: half of what the lamp or flame throws on the ground. The light on the ground is unchanged. Lamp light on
a structure shows at night, as all lamp light does; the flame's light shows by day too. Only what is drawn changes.
