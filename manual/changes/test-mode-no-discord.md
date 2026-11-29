---
title: Keep background test runs away from Discord and the registry
category: internal
release: 26.11.20
targets: []
---

A run with `[Benchmark] Background=yes` in `spawn.ini` now takes no part in any per-user integration, whatever `sun.ini` says. It opens no Discord pipe, sends or clears no Discord status, subscribes to no join events, registers no Discord launch command, takes no part in a Discord overlay hand-off and writes no `InstallPath` to the registry. The debug log records one line, `Discord: disabled in background mode`.

Before this, a test copy that kept `DiscordStatus=1` reached the Discord application of whoever was logged in, because a private Windows desktop does not isolate named pipes. Normal play is unchanged.
