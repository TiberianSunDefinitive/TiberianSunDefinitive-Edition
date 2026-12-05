---
title: Mammoth Mk. II walks without a hitch
category: fix
release: 26.12.2
targets: []
---

The Mammoth Mk. II's walk loop showed its first pose twice in a row, once as the stock last frame and once as the first, so the legs held still for a moment and the walker hitched once every stride. The project's `HMEC.HVA` drops the repeated last frame: the loop now has sixteen evenly spaced poses.
