---
title: Skip the idle Composite-to-Visible copy
category: performance
release: 0.2.0
targets: []
---

When the view is not shaken or zoomed and no dialog is up, the finished
composite picture and the sidebar are uploaded to the presenter without first
copying them into the visible surface. Later dirty presents and window paints
keep that same source so they do not put the uncopied visible surface on
screen. A dialog, shake, or zoom still composites onto the visible surface.
Tile cache copies still wipe objects off the composite before the foreground
pass draws them.
