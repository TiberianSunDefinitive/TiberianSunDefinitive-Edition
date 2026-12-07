---
key: VehicleDestruction
scope: client-settings
label: "Vehicle destruction"
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `SUN.INI`, in the GPU world view. With it enabled, destroyed vehicles, walkers, and crashing aircraft play render-side collapse, carcass, and sinking animations instead of disappearing instantly: light wheeled vehicles spin out or flip, heavy armor undergoes a brief internal cook-off before blowing off turrets/barrels or hull chunks, hovercraft drop off their cushion in a yawing skid, and `SUBTANK` stalls nose-down while `SAPC` explodes cleanly with no lingering hull. Multi-layer `HMEC` mechs buckle their legs and shear off railgun pods, and 2D sprite walkers stagger, shear at the waist, pop turrets where equipped, and topple sideways, with elemental warhead effects for energy, fire, chem/Tiberium, sonic, and EMP kills. Solid-land wrecks linger briefly as smoldering carcasses before slowly sinking into the ground and fading out (or clearing quickly when a live object occupies the cell), airborne aircraft spiral and break up on impact, and deaths over broken ice, deep water, shallow shores, or mutated swamps — as well as live sinking vehicles — react with terrain-specific floes, plumes, oil slicks, bubbles, half-submerged shoal wrecks, or mire splashes. It alters only rendering: unit removal, cargo unloading, and combat timing remain identical for saved games and multiplayer synchronization.
