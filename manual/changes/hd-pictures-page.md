---
title: HD pictures no longer all load again at once
category: fix
release: 26.12.21
targets: []
---

When the graphics memory for HD pictures ran full, every picture in view was loaded again in one
frame, which could be felt as a stutter while scrolling over a large base at 4x. The game now lets go of a
few pictures at a time, those that have not been seen for the longest.

The first seconds of a match no longer stutter either: the pictures of trees and other scenery were
read from the disk between two frames whenever one of them came into view for the first time.
