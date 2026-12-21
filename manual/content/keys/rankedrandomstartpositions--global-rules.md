---
key: RankedRandomStartPositions
scope: global-rules
label: Ranked bounded random start positions
summary: Uses 20 farthest-distance tracked-ground candidates and a 20-failure stop rule when adding missing multiplayer starts.
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]` in `RULES.INI`. When `yes`, missing multiplayer start waypoints pick from up to 20 random clear tracked-ground candidates per start, selecting the candidate farthest from placed and already chosen starts with deterministic first-wins tie breaking, and ending the search after 20 consecutive failed candidate attempts. Eligible placed waypoints retain priority and the list is never padded beyond the requested player count. When `no`, the existing 8-candidate, 400-attempt search applies unchanged.

```ini title="rules.ini"
[General]
RankedRandomStartPositions=yes
```
