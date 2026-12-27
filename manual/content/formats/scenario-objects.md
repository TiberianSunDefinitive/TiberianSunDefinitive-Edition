---
format_id: scenario-objects
title: Scenario object records
summary: Defines the vehicles, infantry, aircraft, structures, and trigger ownership loaded with a scenario.
kind: file
source_files:
- code/unit.cpp
- code/infantry.cpp
- code/aircraft.cpp
- code/building.cpp
- code/trigtype.cpp
- code/tagtype.cpp
- code/house.cpp
- code/scenario.cpp
- code/maprules.h
- code/smudge.cpp
- code/tube.cpp
filenames:
- "<scenario>.INI"
- "*.MAP"
- "*.MPR"
related:
- type: format
  id: ini-syntax
- type: system
  id: starting-forces
- type: key
  id: House
- type: key
  id: Allies
- type: key
  id: NodeCount
- type: key
  id: NewINIFormat
- type: key
  id: UseMPAIBaseNodes
---

Scenario INI files store placed objects as comma-separated entries in `[Units]`, `[Infantry]`, `[Aircraft]`, and `[Structures]`. Every row begins with an owner, an ObjectType ID, and strength; the remaining positional fields carry the location, facing, mission, tag, and type-specific state. The section entry name identifies the row when the engine writes a scenario, while the loader processes rows in their section order.

## Rows that are skipped

A row with fewer fields than its section needs is skipped, and the debug log names it. An empty field does not count, so the fields after it move up by one.

| Section | Fields a row needs |
| --- | --- |
| `[Units]`, `[Aircraft]`, `[Structures]` | Owner, type, strength, cell X, cell Y, facing |
| `[Infantry]` | Owner, type, strength, cell X, cell Y, place in the cell |
| `[Triggers]` | Owner, linked trigger |
| `[Smudge]` | Type, cell X, cell Y |
| `[Tubes]` | Entrance X, entrance Y, facing, exit X, exit Y, first step of the path |

In a map whose [`NewINIFormat`](/keys/newiniformat/) is below `4`, the object rows carry the cell as one number and need one field less.

A row that names a type the game does not have places nothing. Neither does a vehicle, infantry, or aircraft row whose cell lies outside the playfield, or a structure row whose cell the structure cannot stand on. An infantry row's place in the cell is a number from `0` through `4`, and any other number counts as `0`, the middle.

The path of a tunnel in `[Tubes]` holds up to 99 steps, each a direction from `0` through `7`, and ends at `-1`. A tunnel is skipped, and named in the debug log, when an end or a cell of the path lies outside the playfield, when a step is another number, or when it has no step and leads to another cell than its entrance.

An order given on the entrance of a tunnel sends the unit to the cell in front of the tunnel at the far end. Where the exit cell holds no tunnel of its own, the unit goes to the exit cell itself.

## Runtime owners

A HouseType definition and a live house are different things. Rules can register a HouseType that the current campaign or multiplayer session never instantiates. A vehicle, infantry, aircraft, or structure row is created only when its first field names a registered HouseType with a live house in the current session, or a [spawn house](#spawn-houses) whose position somebody holds. An unknown owner or an owner with no live house skips the row before an object is allocated; the type, location, and remaining fields are not used. Other validation, including whether the object can be placed at its requested location, still applies afterwards. Every machine in a multiplayer game creates the same rows, the ones owned by the house it plays included.

Trigger definitions in `[Triggers]` use the same live-owner rule, and a trigger is bound to the live house it resolved to as the scenario loads. The legacy `<none>` owner selects the first registered house type and is accepted only when that house has a live instance. Trigger names are registered before their bodies are read so links may point forward, but a definition whose owner does not resolve is deleted. A link naming a missing or rejected definition remains empty, and a `[Tags]` row naming one receives no trigger and remains inert. Owner names resolve only through registered HouseTypes, the houses in the session, and the spawn houses below.

## Trigger lines

An `[Events]` or `[Actions]` line begins with the number of entries it holds. A line that holds fewer than it announces keeps the ones that are there, and the debug log gives both numbers.

A chain of linked triggers has to end. Where it leads back to its own start, the first of its triggers in `[Triggers]` loses its link, and the debug log names that trigger.

## Spawn houses

A spawn house names whoever starts at one of the eight numbered start positions, waypoints `0` through `7`. It is written `Spawn1` through `Spawn8` or `<Player @ A>` through `<Player @ H>`; both spellings mean the same position, are matched without regard to case, and must be spelled exactly, so `Spawn 1` and `Spawn9` name nothing. No HouseType is registered under these names and a scenario cannot define one. Which house holds each position is settled as the scenario loads, before any team, trigger, or object row is read, so a spawn owner resolves to the house that starts there. [Starting forces](/systems/starting-forces/#the-start-position) owns how positions are handed out; an observer and a house of a passive country never hold one, and a campaign never assigns any.

A vehicle, infantry, aircraft, or structure row owned by a spawn house is created for that house. A spawn house nobody holds, such as `Spawn3` in a two-player game, resolves to nothing: the row is skipped like any other row without a live owner, a `[Triggers]` definition owned by it is deleted, and a [TeamType](/keys/house/) owned by it raises no team. Each owner dropped this way is written to the debug log.

A spawn house may also have a section of its own, `[Spawn1]` through `[Spawn8]`, read for the house holding that position once positions are settled: [`Allies=`](/keys/allies/) in every skirmish or multiplayer game, and the base node keys, [`NodeCount`](/keys/nodecount/) with its numbered entries, when the map sets [`UseMPAIBaseNodes=yes`](/keys/usempaibasenodes/). A section for a position nobody holds is ignored, and the engine does not write these sections back.

Trigger event, trigger action, and team mission parameters that take a house by number accept `50` through `57`, or `4475` through `4482`, as `Spawn1` through `Spawn8`. Any other number that is not the index of a registered HouseType names nothing, `58` through `60` included: an event that needs the house never trips, and an action or mission that needs it does nothing. When the engine writes a scenario, a spawn owner is written as the country of the house it resolved to.

## Vehicle follower IDs

The follower field after a `[Units]` row's bridge flag is the zero-based source-row position of the vehicle that follows it, or `-1` for no follower. OpenTS resolves these links only after every unit row has been considered. Each successfully placed vehicle remains mapped to its original section position, so rejecting an earlier row does not renumber the rows after it. A follower position that is negative, outside the section, skipped for its owner or type, or rejected during placement produces no link; it is never redirected to whichever vehicle happened to occupy the compacted runtime list position. A link that would lead a line of vehicles back to its own start is dropped, and the debug log names the row.
