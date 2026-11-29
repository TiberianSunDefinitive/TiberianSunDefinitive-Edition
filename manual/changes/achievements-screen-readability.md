---
title: Make the Achievements screen easier to read
category: feature
release: 0.2.0
targets:
- type: system
  id: achievements
  effect: changed
---

The Achievements screen shows its categories as two rows of tabs with full labels, each with the key that jumps to it, and the unlocked and locked filter now reads `STATUS` beside them. One summary strip gives the total, the percentage and the tier tallies instead of repeating the count. Every achievement card has the same layout: emblem, name, description, and one status line with the tier, the date earned, the count or LOCKED. A progress bar appears only on achievements that count something and are not yet earned. A hidden achievement shows neither its name nor its tier until it is earned. Achievements under way are listed first, then earned ones, newest first, then the rest, with hidden ones last. The scroll bar can be dragged, and the wheel scrolls from anywhere on the screen.
