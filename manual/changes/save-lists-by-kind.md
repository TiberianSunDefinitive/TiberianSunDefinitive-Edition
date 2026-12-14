---
title: Campaign and skirmish saves in separate lists, and a campaign page entry
category: feature
release: 26.12.13
targets:
- type: system
  id: v2-shell
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The save, load and delete lists split single-player saves in two: CAMPAIGN holds campaign saves
and autosaves, SKIRMISH holds skirmish and World Domination Tour saves. Each tab shows how many
saves it holds; click it or press Tab to switch. In a game the menus open on the kind being played,
and the save menu stays on it. The Archive on the main menu opens on the kind of the newest save.

The campaign page has a SAVED CAMPAIGNS entry that opens the load list on campaign saves only. It
is greyed out while there are none, and backing out of the list returns to the campaign page.
