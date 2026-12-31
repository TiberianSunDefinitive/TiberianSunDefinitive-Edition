---
key: DiscordStatus
scope: client-settings
label: Discord status (CnCNet copy)
when_omitted:
  kind: value
  value: "1"
---

`[CnCNet] DiscordStatus` in `SUN.INI` is the copy of `[Discord] Status` used by CnCNet and earlier builds. A value of `0` disables Discord status updates and Discord invitations even when `[Discord] Status=yes`. The **Discord status** switch under **Options > Online** writes the same value to both sections. The test harness sets it to `0` in a test copy of `SUN.INI`.
