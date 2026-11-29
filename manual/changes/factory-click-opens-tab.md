---
title: Clicking your own factory opens its sidebar tab
category: feature
release: 26.11.14
targets:
- type: system
  id: sidebar
  effect: changed
- type: system
  id: production
  effect: changed
---

Clicking one of your own factory buildings opens the sidebar tab it builds for: a war factory or helipad opens Vehicles and aircraft, a barracks or Hand of Nod Infantry, and a Construction Yard Structures. It works with the "Multiple build queues" rule on or off, in the new sidebar and the classic one, and when the building was already selected. With the rule on it also selects that building's queue, except for aircraft, which have one queue. Nothing happens when a box selection holds several buildings and nothing else, while you place a structure or aim a super weapon, or for observers. Opening the tab is local and sends no event.
