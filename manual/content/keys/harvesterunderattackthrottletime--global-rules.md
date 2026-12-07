---
key: HarvesterUnderAttackThrottleTime
scope: global-rules
label: "Harvester alert cooldown"
when_omitted:
  kind: value
  value: "0"
---

```ini title="rules.ini"
[AudioVisual]
HarvesterUnderAttackThrottleTime=0.5
```

Minimum interval in minutes (at `900` game frames per minute, clamped at or above `0.0`) between consecutive "Harvester under attack" EVA announcements and radar alert events for the local player (`HarvesterWarning::Should_Alert`). When set to `0`, every damaging hit by an attacker triggers an alert as in the original game. The cooldown timestamp sits outside simulation CRC and save state and resets when a scenario clears.
