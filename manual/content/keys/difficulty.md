---
key: Difficulty
summary: The campaign difficulty as a slider position, 0 for Easy, 1 for Normal and 2 for Hard.
see_also: ["system:difficulty"]
when_omitted:
  kind: value
  value: "1"
---

Both the difficulty slider on the campaign selection screen and the one in the game options — the latter only while no game is running — write this position, and both offer the three settings only. The value is used at the start of each campaign mission: it becomes the [difficulty slot](/systems/difficulty/#from-the-setting-to-a-slot) of every house under the player's control, and `2` minus it becomes the slot of every other house. A scenario outside a campaign ignores it and takes its difficulty from the session instead.

A figure below `0` is taken as `0`, and one above `2` as `2`.
