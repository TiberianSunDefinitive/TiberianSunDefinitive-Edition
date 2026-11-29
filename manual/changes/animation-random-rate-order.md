---
title: RandomRate keeps both of its rates
category: fix
release: 26.11.1
targets: []
---

`RandomRate=` on an animation type gives a minimum and a maximum rate per minute. Because the larger rate means the shorter delay, the two delays came out in the wrong order and were collapsed to one value. They are now put in order, so the animation restarts after a random delay between the two. This changes the simulation.
