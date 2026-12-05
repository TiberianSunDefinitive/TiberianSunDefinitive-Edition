---
key: DiscordInvites
summary: "Whether the game registers with Discord so a friend's Join starts it."
when_omitted:
  kind: value
  value: "1"
---

Read from `[CnCNet]`, the copy of `[Discord] Invites` that the CnCNet client and earlier builds use; 0 turns it off whatever `[Discord] Invites` says. With it on, the game reads the stored Discord launch command and writes the registry keys only when the stored command differs from the running `Game.exe`.
