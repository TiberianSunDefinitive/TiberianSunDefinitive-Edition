---
title: Draw every sprite when a wide view needs many colour tables
category: fix
release: 26.11.9
targets: []
---

In the GPU world view a frame that needed more distinct lit colour tables than the 252 slots the
sprite pass holds silently dropped the sprites emitted last, so infantry, building flags and
other extras vanished at 4K on missions with many tinted cells, such as Dogma Day Afternoon. Each
set of interchangeable tables now keeps a slot before any set gets a second, and the tables that
find none draw from the nearest tint of their set, a little off in colour instead of missing.
