---
title: Place, label and remove beacons with a ring, without the keyboard
category: feature
release: 26.12.17
targets:
- type: command
  id: PlaceBeacon
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

With the HUD, a press on the battlefield in beacon mode opens a ring around that point with ten choices, each an icon and a short name. Clockwise from the top they are Attack here, Defend here, Regroup here, Need help here, Enemy spotted, Build here, Scout here, Danger, Type... and Remove. The middle of the ring stays open, so the place itself is in view. Hold the press, move to a message and let go, and the beacon goes up with that message in one gesture; let go in the middle for a beacon without a label, or on the tenth choice, which reads Cancel while a beacon is being placed, to place nothing. A plain click places the beacon at once, as before, and the ring stays open around it in place of the typed label line: click a message to label it, Type... to type your own words in the message line, Remove to take it away again, or the middle or outside to leave it plain. A press on the radar in beacon mode opens the same ring at the edge of the battlefield, now also with nothing selected.

A click on one of your own beacons opens the ring on it, to give it another message or remove it; the middle keeps its label. Enter and Delete still label and remove the selected beacon, and work in the ring too. A right click closes the ring; while a beacon is being placed it leaves beacon mode on, and after a click has placed one beacon mode has already ended. Escape leaves beacon mode. Beacon mode ends once a beacon has been placed, labelled, removed or cancelled through the ring. When the ring would leave the screen or reach the superweapon cards it is moved in and a dashed line ties it to the point. At the beacon limit and for a point off the map the press is refused as before.

A message travels as the beacon's ordinary label, so allies see "X beacon: Attack here" as before, and the beacon's name plate shows the message's icon beside the words. The icon is worked out from the words wherever the beacon is drawn: on an ally's machine, in a recording and after a saved game is loaded. A label typed to match a message gets its icon too. Nothing new is saved or sent. With the classic sidebar, or while a chat line is being typed, a click still places the beacon as before.
