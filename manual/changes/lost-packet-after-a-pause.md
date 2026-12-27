---
title: Repeat a lost packet within a second after a long pause
category: fix
release: 26.12.20
targets: []
---

A network match repeats a lost packet a little later than the round trip it has measured. After one machine had stood still for many seconds that measure was far too long, and a packet lost then could hold every player up for a minute. It is now repeated within a second at the latest.
