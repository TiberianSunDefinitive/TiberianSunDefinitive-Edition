---
title: Keep the current side's archives when the new side cannot be mounted
category: fix
release: 26.11.1
targets: []
---

Changing sides to one whose side archive is missing no longer releases the current side's archives first. The game checks that the new side's required archives exist before it lets go of the old ones.
