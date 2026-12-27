---
key: Script
summary: The Script whose team missions a team of this type carries out.
see_also: [TaskForce, House, Tag, "system:ai-team-production"]
when_omitted:
  kind: value
  value: none
---

Each team built from this TeamType is given its own running copy of the named Script and works down its mission list one line at a time; when the list runs out, the team is deleted. Because the copy is per team, several teams of the same type run the same script independently.

```ini title="ai.ini or map file"
[MyRaidTeam] ; example TeamType
Name=Raid team
House=Nod
TaskForce=MyRaidForce ; defined under [TaskForces]
Script=MyRaidScript   ; defined under [ScriptTypes]
```

The value is matched against the registered ScriptType IDs. `<none>` and `none` clear the reference outright, and a name that no `[ScriptTypes]` entry registers is not an error: a fresh ScriptType is registered under that name with no missions in it. A typo therefore produces an empty script rather than a missing one, and a team given an empty script is deleted the first time it tries to advance. A [Reinforcement (team)](/mapping/actions/taction-reinforcements/) is the exception: rather than let an empty script through, it writes an attack-waypoint mission into the ScriptType itself, permanently, for every later team of that type.

:::caution[A TeamType with no Script at all raises no team]
Omitting the key, or clearing it with `<none>`, leaves nothing for a team to follow, and no team is created from the type. A [Reinforcement (team)](/mapping/actions/taction-reinforcements/) delivers nothing, [Create Team](/mapping/actions/taction-create-team/) and the AI triggers raise nothing, and a script that changes a team into this type goes on to its next line instead. Point every TeamType at a Script, even an empty one.
:::
