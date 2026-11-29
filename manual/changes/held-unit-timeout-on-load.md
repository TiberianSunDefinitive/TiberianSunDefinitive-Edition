---
title: HeldUnitTimeout follows the loaded save's ruleset
category: fix
release: 26.11.4
targets: []
---

Loading a save now re-reads `HeldUnitTimeout=` from the save's own ruleset. Before, it kept the value of the last ruleset processed, so a held finished unit could be refunded after the wrong number of seconds.
