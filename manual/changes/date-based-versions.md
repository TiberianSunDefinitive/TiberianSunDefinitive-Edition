---
title: Number releases by date and keep save stamps apart from the release number
category: internal
release: 26.11.0
targets: []
---

Releases are now numbered by date, `YY.MM.patch`: 26.11.0 is the first release of November 2026, a later release in the same month raises the patch, and the first release of a new month is `YY.MM.0`. The numbers of earlier releases (0.1.0 to 0.2.41) are unchanged in the release registry, and 26.11.0 follows 0.2.41. The old 0.2.x numbers clashed with the 0.2 line of the upstream project.

The save format stamp is now a counter of its own that grows by one when the saved layout changes. It no longer takes the larger of the release number and the newest stamp, so the release number can no longer run into the stamp range. Every stamp issued so far keeps its value and meaning, and every save that loaded before still loads. A match still refuses a peer on another release, and also a peer whose build writes a different save layout.
