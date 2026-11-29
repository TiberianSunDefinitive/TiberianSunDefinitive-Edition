---
title: Refuse a match when the players' rules differ
category: feature
release: 26.11.5
targets: []
---

Players now compare the rules they will play with when a match starts, whether it was set up through the lobby, a launcher or CnCNet. The check covers the ruleset, the rules, art and AI files in force, the Firestorm files, the game mode definitions and, for a build that is not an official release, the commit it was built from. A player whose files differ from the others' is refused with the "scenarios do not match" message at the start instead of drifting out of sync minutes later. A build of another release, or a 32-bit and a 64-bit build, was already refused.
