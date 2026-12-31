---
title: World supersampling on Auto keeps up with the graphics card
category: feature
release: 26.12.21
targets: []
---

With the camera zoomed in, World supersampling = Auto now draws less when most pictures of a second take the
graphics card longer than a sixtieth of a second: first the lights and the weather at one pixel per map pixel,
then the battlefield at half its pixels. It takes the detail back once the card has had ten easy seconds. The
settings 1x and 2x are never changed.
