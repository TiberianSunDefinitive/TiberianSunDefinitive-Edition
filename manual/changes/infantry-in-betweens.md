---
title: Infantry with in-between pictures glide between ticks
category: feature
release: 26.12.20
targets:
- type: key
  id: SmoothStructureAnims
  effect: changed
- type: system
  id: infantry-animation
  effect: changed
---

`E1GDI.SHP`, `E1NOD.SHP`, `ENGINEERGDI.SHP`, `ENGINEERNOD.SHP` and, for every other soldier, its picture name followed by `HD` (`E2HD.SHP`) may hold more pictures than the stock sheet, on the same canvas or a larger one (soldiers are drawn about its middle). The stock pictures come first, then the in-betweens, then the shadows of all of them in the same order. `INFFRAMES.INI`, loose or in a MIX file, has one section per sheet:

```ini
[E1GDI]
Stock=292
Walk=292,4
```

`Stock=` is the stock sheet's picture count. `Walk=`, `Crawl=`, `FireUp=`, `FireProne=`, `LieDown=`, `GetUp=`, `Idle1=`, `Idle2=`, `Die1=`, `Die2=`, `Die5=`, `Fly=`, `Hover=`, `FireFly=`, `Tumble=` and `Turn=` give the first in-between and how many parts each stage is split into. In-between `s` after stage `k` of facing `d` is `first + (d * stages + k) * (parts - 1) + (s - 1)`. `Turn=` is for a soldier turning while it stands ready. The last stage holds its picture, except in walking, crawling, flying and hovering, which run on into the first stage, and in lying down and getting up, which run on into the pose that follows.

A soldier drawn from such a sheet glides between ticks, and its picture is chosen for the moment its body is drawn at. All other infantry step with the tick as before. A larger sheet without a matching section leaves the stock picture. The classic look, and HD artwork switched off, keep the original sprite of these soldiers. `SmoothStructureAnims=no` and frame-checksum runs draw the stock pictures at the tick's position. Simulation, saves, multiplayer and click positions are unchanged.

The original art lends some pictures to several characters. In the HD view these have sheets of their own, found by the type and the `Name=` a map gives it (the first letters count, in any case):

| Picture | Who | Sheet |
| --- | --- | --- |
| `SLAV` | type `SLAV`, name "Slavi..." | `SLAVHD.SHP` |
| `SLAV` | "Riot..." | `RIOTHD.SHP` |
| `SLAV` | "Commander..." | `MICHAELHD.SHP` |
| `SLAV` | "Captured Commander..." | `CMDNODHD.SHP` |
| `SLAV` | "Hassan..." | `HASSANHD.SHP` |
| `SLAV` | "Toxin..." | `TOXINHD.SHP` |
| `SLAV` | "Priest..." | `PRIESTHD.SHP` |
| `SLAV` | everyone else, such as the Elite Cadre | `ELITEHD.SHP` |
| `MUTANT` | "Jake..." | `JAKEHD.SHP` |
| `CIV2` | "Mortimer..." | `MORTIMERHD.SHP` |
| `CIV3` | type `CTECH`, unless named "Believer..." | `TECHGDI.SHP`, `TECHNOD.SHP` by side |

A character whose own sheet is missing takes the sheet of the picture it borrows (`SLAVHD.SHP`, `CIV3HD.SHP`).

A soldier can have several looks: `GHOSTHD_2.SHP` and `GHOSTHD_3.SHP`, each with its own `.TC32`, beside `GHOSTHD.SHP` (up to `_9`, counted up to the first number that is missing). All of them follow the one section `[GHOSTHD]`. Every soldier keeps one look for as long as it exists, and about equally many wear each. Where the stock picture has several true-color looks itself (`DOGGIE.TC32`, `DOGGIE_2.TC32`, `DOGGIE_3.TC32`), the sheets `DOGGIEHD.SHP`, `DOGGIEHD_2.SHP` and `DOGGIEHD_3.SHP` answer to the same numbers, and so do `DOGGIEHD.TC32`, `DOGGIEHD_2.TC32` and `DOGGIEHD_3.TC32` beside a single `DOGGIEHD.SHP`: an animal keeps the look it has, and one whose look has no larger sheet is drawn from the stock-size picture.

`FLAMEGUYHD.SHP` and `WEBGUYHD.SHP`, each with an optional `.TC32`, replace the burning soldier and the soldier caught in a web. They need exactly as many pictures as the original file, on the same canvas or a larger one, and no section in `INFFRAMES.INI`. The HD view lays no flame of its own over the burning soldier's sheet.

The bodies that dead soldiers leave (`DeadBodies=`) can have a GDI and a Nod sheet: `DEATH_AGDI.SHP` and `DEATH_ANOD.SHP` for `DEATH_A`, by the same rule of size and count. The side is the dead soldier's, and it is kept in a save. Which body is left is chosen as before. Bodies from a save made before this change keep the original picture.

A shadow in such a sheet is the soldier's own, cast right and slightly up as the HD view draws painted shadows, and it runs on under the body: it is drawn before the body, with the soft edge. For all other infantry the HD view still makes the shadow from the body picture.
