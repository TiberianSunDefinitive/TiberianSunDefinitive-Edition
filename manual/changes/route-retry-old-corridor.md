---
title: Keep route retries free of earlier matches
category: fix
release: 26.12.20
targets:
- type: system
  id: route-search
  effect: changed
---

A route search that had reached the last block of its corridor compared the next blocks with an entry past the corridor's end. That entry was left there by an earlier search, possibly one of an earlier match. If the search then failed, the entry could decide which block links the retry avoided, so in a network game two computers could choose different routes and go out of sync. The search now stops at the corridor's end.
