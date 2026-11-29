---
title: Watch one house from an observer's sidebar
category: feature
release: 0.2.1
targets:
- type: system
  id: observers
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

On the v2 sidebar an observer, and a defeated player who was given the whole map, gets an eye
mark and OBS in grey at the head instead of a faction's logo and name. While no house is
watched the credits and power boxes are blank, the repair, sell, power and waypoint buttons,
the build tabs and the build grid are gone, and a list of the playing houses in their colours
takes their place. Clicking a house in the list, or any structure or unit of a house on the
map, watches that house: the head shows its name and colour beside OBS, the boxes show its
credits, income and power, and the tabs and grid show what its factories are building and
have queued, with progress. Nothing on a watched house's sidebar can be clicked to act on it.
Escape, a click on open ground or the eye at the head of the house switcher goes back to no
house. The choice is local: it is not saved or sent, and the map stays fully revealed.

Edge scrolling over a zoomed observer view now moves the picture as fast on screen as at 1x,
and a drag over a zoomed view (a right-drag scroll or a click that moves a little) is measured
in the same pixels as the press that started it.
