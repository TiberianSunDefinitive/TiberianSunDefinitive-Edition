---
key: TaskForce
summary: The TaskForce whose composition a team of this type recruits and builds toward.
see_also: [Script, House, Group, Max, "system:ai-team-production"]
when_omitted:
  kind: value
  value: none
---

The named TaskForce is the team's roster. Its member lines are the slots [recruitment](/systems/ai-team-production/#recruitment) fills one at a time and the unfilled places a computer house builds toward; the total of their quantities is the strength the team counts as full at. A reinforcement group creates exactly those members instead of recruiting them. The TaskForce also supplies the team's recruitment [`Group`](/keys/group/#scope-taskforce) whenever the TeamType leaves its own unset.

```ini title="ai.ini or map file"
[MyRaidTeam] ; example TeamType
Name=Raid team
House=Nod
TaskForce=MyRaidForce ; defined under [TaskForces]
Script=MyRaidScript   ; defined under [ScriptTypes]
```

The value is matched against the registered TaskForce IDs. `<none>` and `none` clear the reference, and a name that no `[TaskForces]` entry registers is not rejected: a fresh, empty TaskForce is created under that name. A team built on an empty one wants nobody, so it never reaches full strength and never starts its script — outside a campaign the unfilled-team rules dissolve it after a delay, and in a campaign it sits there for the rest of the mission.

:::caution[A TeamType with no TaskForce at all raises no team]
Omitting the key, or clearing it with `<none>`, leaves the reference empty, and no team is created from the type. A [Reinforcement (team)](/mapping/actions/taction-reinforcements/) delivers nothing, [Create Team](/mapping/actions/taction-create-team/) raises nothing, a script that changes a team into this type goes on to its next line instead, and [AI trigger selection](/systems/ai-team-production/#which-triggers-are-eligible) passes the type over.
:::
