---
title: Add a Prone order to the command bar
category: feature
release: 0.2.3
targets:
- type: command
  id: ProneOrder
  effect: added
---

Under the Definitive rules the command bar gains a Prone button after Scout, with the same command
on Alt+P. It toggles a hold on the selected infantry: held soldiers lie down, crawl when moved, fire
prone and stay down until released or until they enter a transport or structure. Civilians, cyborgs
and jumpjet infantry are left out. The hold is kept in saves. The order is refused on the Classic
and CnCNet rules, where the button is not shown.

Enemies that pick their own targets notice a held soldier only within `ProneHoldDetection=` percent
of their scan range (`[General]`; code default 100%, no effect; the Definitive rules set 60%), never
less than two and a quarter cells. A soldier that fired within its last reload is noticed at the full range.
Orders given by hand, retaliation, cloak sensors and shroud are unchanged.
