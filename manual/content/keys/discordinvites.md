---
key: DiscordInvites
summary: Enables Discord friend invites together with the Discord settings in SUN.INI.
when_omitted:
  kind: value
  value: "1"
---

The game reads `[CnCNet] DiscordInvites` as the CnCNet copy of `[Discord] Invites` in `SUN.INI`. A value of `0` disables [Discord friend invites](/using/discord-invites/) even when `[Discord] Invites=yes`. The **Discord invites** switch under **Options > Online** writes both values.

With both values and Discord status on, you can invite a selected Discord friend to a CnCNet room or to a private game over an Epic relay. The game also listens for invites and updates the Windows launch command only when the stored command differs from the running game.
