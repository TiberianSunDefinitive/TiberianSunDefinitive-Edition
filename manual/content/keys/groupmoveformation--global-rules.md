---
key: GroupMoveFormation
scope: global-rules
label: "Group move formation"
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]`. At `yes`, a group ordered to move on open ground keeps its shape and spacing around the clicked cell instead of packing round it; a group spread wider than a few cells is drawn in while keeping its shape, and a unit whose spot is blocked takes the nearest free cell. The cells are worked out on the machine of the player who clicks and sent as ordinary orders. The game's rules set it to `yes`.

```ini title="rules.ini"
[General]
GroupMoveFormation=yes
```
