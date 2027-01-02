---
title: Native incremental updater and in-game update screens
category: feature
release: 26.12.22
targets:
- type: system
  id: v2-shell
  effect: changed
---

Adds the standalone `TSDE-Updater` executable, `tsde-patchpack` authoring tool, and in-game update notification, patch notes, progress, and verification dialogs reading `[Updater]`/`[Update]` fields from `OPENTS.INI`. Supports detached Ed25519 signature verification against a pinned public keyring, atomic staging, protected user-data preservation, and offline-safe startup behavior.
