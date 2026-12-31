---
title: Aircraft keep their own pad at heliports
category: fix
release: 26.12.20
targets: []
---

Aircraft flying home to a heliport with several pads when a game was saved could land on one pad while another was booked for them. They never reloaded there. Saves carry who has which pad and how far each has reloaded from save format `0x000279`. In an older save each aircraft gets the pad it is flying to. An aircraft reloading under the cloak of a Stealth Generator also lost its pad, even without a load, and keeps it now. This changes the simulation.
