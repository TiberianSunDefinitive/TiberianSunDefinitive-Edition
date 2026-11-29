---
title: Compare the map and modified builds at match start
category: fix
release: 26.11.6
targets: []
---

The check at the start of a match now also covers the map, so two players whose copies of the same map differ are refused with the "scenarios do not match" message instead of drifting out of sync later. A development build with uncommitted changes now differs from a clean build of the same commit, and from another modified build, because its changed files are digested too. Official builds are unaffected, and a match started from a saved game compares the save as before.
