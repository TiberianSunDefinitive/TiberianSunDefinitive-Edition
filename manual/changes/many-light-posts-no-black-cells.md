---
title: Ground and objects no longer draw black where many light posts overlap
category: fix
release: 26.11.26
targets: []
---

A cell stores its ambient and tile brightness in 16-bit values. Where dozens of light posts overlapped, their sum passed that range and wrapped, so the ground and the objects standing on it drew black in patches. The sums are now held in wider values and stop at full light, as the rest of the lighting already did. The lights themselves are unchanged.
