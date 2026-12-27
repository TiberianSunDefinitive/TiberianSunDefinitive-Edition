---
title: Take every waiting network packet at once
category: fix
release: 26.12.20
targets: []
---

The game took one network packet for each look at its window messages. On a computer that draws slowly, or in a match with many players, more arrived than that, and what a player sent could wait there for several seconds while the match stood still. Everything that has arrived is now taken at once.
