---
title: Keep the missed-command check working past 65535 commands
category: fix
release: 26.11.5
targets: []
---

A network player's running command count was sent in 16 bits, and the receiver stopped following it once it wrapped. After one player had issued 65,535 commands in a match, the check that notices a lost command packet silently switched off for that player. The receiver now follows the count across the wrap, so the check works for the whole match. The packets are unchanged.
