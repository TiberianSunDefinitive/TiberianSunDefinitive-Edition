---
title: Rival superweapon warnings and the achievement line are no longer dropped
category: fix
release: 26.12.13
targets:
- type: system
  id: superweapons
  effect: changed
- type: system
  id: achievements
  effect: changed
---

The warnings about a rival's superweapon (charging when it is built, ready, launched, drop pods incoming, firestorm active) and the "achievement unlocked" line now wait in the announcer queue like the original lines. Before, any original line that was already waiting, or that came within the second before the warning started, removed the warning from the queue, so a superweapon built during a busy moment was never announced.
