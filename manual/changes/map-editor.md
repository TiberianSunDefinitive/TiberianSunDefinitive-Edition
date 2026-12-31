---
title: Map editor with live play on the main menu
category: feature
release: 26.12.20
targets:
- type: system
  id: v2-shell
  effect: changed
---

**Map Editor** on the main menu opens a map or a campaign mission with time held and the whole battlefield in view. The sidebar then offers vehicles and infantry to place for any side, and tools to move, copy and remove them, while scrolling, selection and orders work as usual. **Play** lets the battle run live and brings the usual sidebar back. It can be held again at any time and advanced one frame at a time. **Reset** goes back to the starting setup and **To mark** to a marked moment. The battle is unrated, and campaign progress stays as it is.

**Scripting** (`F6`) opens the map's triggers, teams, task forces, scripts, AI triggers, variables, houses and waypoints. Events, actions and script steps are chosen from lists that say what each does, every item shows what uses it, and faults such as a missing team or a waypoint that was never placed are listed. Waypoints, trigger cells and trigger units are picked on the battlefield. Closing the page starts the battle again with the changes. Once time has run, they wait for the next Reset. Every change can be undone.

**Save** (`Ctrl+S`) and **Save as** (`Ctrl+Shift+S`) write the scripting to a map of your own under `Maps\Custom`, missions under `Maps\Custom\Missions`. The game's own maps are never changed. Units placed by hand are not saved yet.
