---
title: Tiberium creatures
summary: "Wild animals that live on one kind of ground each, and how many of them a match gets."
category: maps-scenarios
keys:
  - Habitat
  - HabitatRange
  - HabitatStorm
  - HideFrames
  - StartHideFrame
  - WildBehavior
  - WildFlee
  - WildGas
  - WildGlow
  - WildGlowPower
  - WildGlowReach
  - WildGlowStorm
  - WildGrowAge
  - WildGrowMax
  - WildGrowsInto
  - WildHeal
  - WildHeight
  - WildHunts
  - WildlifeCells
  - WildlifeMax
  - WildlifePack
  - WildQuiet
  - WildRodRange
  - WildRodStrikes
  - WildSeedChance
  - WildSense
  - WildSlow
  - WildSlowTime
related:
  - type: system
    id: ion-storms
  - type: system
    id: movement-and-terrain
  - type: system
    id: map-generation
  - type: format
    id: spawn-ini
---

Seven kinds of animals live on the map in skirmish and multiplayer matches. Each is bound to one kind of ground and never leaves it, so a player who stays off that ground is safe from it. They attack every player alike, computer players included, and leave each other alone. None lives in the Snow theater.

## The animals

| Animal | Where | What to expect |
| --- | --- | --- |
| Young Floater | Water | Packs of 3 or 4. Its shock runs through water: everything in connected water within 3 cells is hit, half as hard with every cell. Land and bridges stop it. One that is 3 minutes old and lives through an ion storm turns into a Tiberium Floater, which can leave the water. |
| Cascade Siphon | Pools below waterfalls and dams | Leaves everybody alone who stays more than a cell away. Stings what passes under it and halves its speed for 3 seconds. Heals near the falls. |
| Dredge Amalgam | Large, open water | Hidden under the surface. Rises when a hovercraft or an amphibious vehicle comes within 4 cells, sprays acid at a range of 4 cells, and sinks after 12 quiet seconds. |
| Silt Visceroid | Shores and swamps | Lies flat until something comes within 2 cells, then attacks with slime. Lies down again after 8 quiet seconds. |
| Storm Cyst | The air, during an ion storm | Comes over the edge the wind blows from and drifts across cliffs and bases. It does nothing by itself. Shot down, it bursts into Tiberium gas and may leave a cell of Tiberium. When the storm ends it dries up without gas. |
| Ion Kite | Rims of cliffs | Rooted. In an ion storm its sail opens, and lightning meant for a place within 8 cells strikes it instead without hurting it. After 3 strikes it discharges at the nearest unit within 5 cells. |
| Mole Hound | Ruins, pavement and tunnel mouths | Packs of 3 or 4. Blind: it notices only what moves or fires within 6 cells and loses you after 2 seconds of standing still. Runs back to its den when it is badly hurt. |

A hidden animal cannot be selected or targeted, and no sensor finds it. Damage to the area still hurts it.

In `SPATIAL.INI`, a `[WorldSwap]` entry can give one creature weapon its own sound. For example, `OBELMOD1@FaunaDischarge` changes the Ion Kite discharge without changing other weapons that use `OBELMOD1`. The Young Floater shock and Cascade Siphon sting also use their weapon names for this lookup.

To replace a death sound, use `LifeformDeath@` followed by the creature's type ID in the same section. For example, `LifeformDeath@SIPHON` selects the Cascade Siphon alone. This works even for a creature with no `VoiceDie` entry. If the replacement is missing, the creature uses its usual death sound or stays silent if it has none.

## At night and in storms

Some of the animals give light, mostly at night. The Young Floater, the Cascade Siphon and the Mole Hound glow faintly in the dark and tint the ground under them. The Storm Cyst flickers and the Ion Kite glows during an ion storm, by day as well; the kite shines brighter with every strike it has drawn, so a bright one is about to discharge. The Dredge Amalgam and the Silt Visceroid give no light, and no animal gives any while it is hidden. With "Reduce flashes" on, the kite does not flash and the cyst does not flicker.

## Turning them off

The animals have no setting of their own. On a generated map the "Tiberium life" setting of the generator decides: with that off there are no animals, and a higher figure in the map seed gives more of them. In a World Domination battle the territory decides. Any other skirmish or multiplayer map has them wherever its ground suits them.

Onslaught, Sole Survivor, Meat Grinder, the disc arena and modes with `DerrickEconomy=yes` never have them. Campaign missions have only those their map file places.

## How many there are

The number follows from the ground. Each type gets one animal for every [`WildlifeCells`](/keys/wildlifecells/) cells of its habitat in the playable part of the map, up to [`WildlifeMax`](/keys/wildlifemax/). When that adds up to more than 18, the most numerous types give way. Storm Cysts come on top, at most 6 at a time, so there are never more than 24 animals placed by the game. Young Floaters that have grown up do not count.

The map is stocked when the match starts. After that, every 20 seconds there is one chance in four that one type, picked at random, gets a missing pack back. Animals never appear within 10 cells of a player's unit or structure, within its sight, or within 12 cells of a start position.

## Placing them on a map

A map can place any of the types, for the house `Neutral`, in every kind of match including missions. A type that the map puts on the wrong ground, or in the Snow theater, is removed when the map loads and named in the log. The ground is judged as the map has it at the start: a town that is destroyed keeps its animals, and new pavement attracts none.

An animal keeps close to the cell where it entered the map and goes back there when its prey leaves its ground. If the way back is cut off, it settles where it is. A transport does not take an animal on board. A team with `Droppod=yes` lands its animals on the nearest suitable ground within 3 cells; an animal that finds none does not arrive.

## Making your own

Any vehicle or infantry type with [`Habitat`](/keys/habitat/) is an animal in this sense. [`WildBehavior`](/keys/wildbehavior/) sets what it does.

```ini title="rules.ini"
[MARSHBUG]
Habitat=Swamp,Shore
WildBehavior=Ambush
WildSense=2         ; cells
WildQuiet=8         ; seconds
WildlifeMax=5
WildlifeCells=150
WildlifePack=1,2
Primary=MarshBite
```

[`WildGlow`](/keys/wildglow/) in the type's art section gives it a light of its own:

```ini title="art.ini"
[MARSHBUG]
WildGlow=120,235,90
WildGlowPower=0.08
WildGlowReach=1.5   ; cells
```

A weapon that should do its full damage needs a warhead with `Spread=` above 0. The animals' state is saved with the game from save format 0x000267; an older save loads without them.

### Several looks for one type

A true-color picture lies beside the SHP it replaces: `MARSHBUG.TC32` beside `MARSHBUG.SHP`. Further pictures named `MARSHBUG_2.TC32` to `MARSHBUG_9.TC32` give the type more looks. They count up to the first number that is missing. If the first picture is missing or does not fit, the others are not used. The pictures of vehicles and infantry have to lie loose beside the program: they are not read from a MIX file.

Every vehicle or infantry instance of the type wears one of the looks for as long as it exists, also after a save is loaded, and about equally many wear each. All computers in a match show the same look. It has no effect on the match. Structures, animations and cameos use the first picture only.

All looks have to be made against the same SHP: the same canvas, the same number of frames and the same SHP checksum. A picture that does not fit is left out, with a `[TC32]` line in the debug log, and the other looks stay.

An infantry type can carry the same looks in larger sheets with in-between pictures: `NAMEHD.SHP`, `NAMEHD_2.SHP` and so on, each with its own `.TC32`, or one `NAMEHD.SHP` with a `.TC32` for every look. In the first form a missing number is allowed: animals with that look keep the stock-size picture.
