---
key: Invites
scope: client-settings
label: Discord invites
when_omitted:
  kind: value
  value: "yes"
---

In `SUN.INI`, `[Discord] Invites=yes` with Discord status enabled lets the game register its launch command and send and receive [Discord friend invites](/using/discord-invites/). **Invite a Friend** lets you select a friend for a CnCNet room. A [Private Play](/systems/private-play/) invitation leads to a two-player game and requires the Epic relay helper.

`Invites=no` disables both kinds of Discord invitation and leaves status unchanged. The game also reads `[CnCNet] DiscordInvites`. Either section can turn invites off. The **Discord invites** switch under **Options > Online** writes both values.
