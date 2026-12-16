---
key: CliffJump
scope: client-settings
label: "Soldiers jump off cliffs"
see_also: ["system:developer-mode"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Developer]`. A soldier beside a cliff whom you click down to about the same spot below ten times in a row walks to the edge, jumps off and dies. `CliffJump=no` stops the game counting your clicks, so your soldiers never jump; it acts only while `[Debug] Developer=yes`. It covers your own orders only: in a network game each player has their own setting. The row "Soldiers jump off cliffs" on the Developer options page writes it back to `sun.ini`.
