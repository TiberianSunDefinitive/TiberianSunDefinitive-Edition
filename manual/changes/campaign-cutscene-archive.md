---
title: Add a cutscene archive to the campaign page
category: feature
release: 26.12.13
targets:
- type: system
  id: v2-shell
  effect: changed
---

The campaign page has a new entry, CUTSCENES, below SAVED CAMPAIGNS. It opens a screen that lists the movies of the
four campaigns (Tiberian Sun and Firestorm, GDI and Nod) by mission: introductions, openings, transmissions,
victory and aftermath movies, the briefings played between missions and the endings. The list is read from the
campaign's own map files, so a mod's maps list their own movies. A movie is open once a mission that plays it is
complete in the profile's campaign record; until then it is shown locked as CLASSIFIED. An open movie plays full
screen with the game's own player, the restored version where one is installed and the captions as in play; a
transmission is shown stretched to the screen. A movie whose file is not installed is listed as NOT INSTALLED and
cannot be started. Missions won before profiles existed have no record and open their movies when won again.
Defeat movies and the start-up and title movies are not listed.
