---
title: World Domination Tour holds twelve theatres
category: feature
release: 26.12.17
targets:
- type: system
  id: world-domination
  effect: changed
---

The tour can hold twelve theatres of 30 territories, 360 in all: North America, Europe and East Asia as before, then
the Arctic, Latin America, North Africa, Sub-Saharan Africa, the Middle East, Central Asia, Russia, South Asia and
Oceania. A new theatre is on the globe once `Shell\WDTMAP_V2.TXT` holds its outlines, and its territories take their
names and rules from its sections of `WDTRULES.INI` (`[Maps]` 4 to 12); without those sections they use the compiled
rules and show placeholder names such as "Arctic 07". The three existing theatres, their names and their rules are
unchanged. `Owners` in `WDT.INI` `[Tour]` grows to 360 values; an older record with 60 or 90 values still loads, and
the later theatres start from their opening front.

On the tour screen `F1` to `F12` turn the globe to the theatres in table order, `Page Up` and `Page Down` step to the
previous and next theatre, and changing theatre scrolls the front list to that theatre's contested territories. When
the theatre cards do not all fit, only the theatre in view shows its counts and the others show their key, name and
strip. The battleground dispatch lists the fronts of the theatre in view first. Battlefield previews are made for the
contested territories and the theatre in view; a held territory elsewhere gets its preview when the mouse is over it.
The main menu's tour view counts theatres instead of continents.
