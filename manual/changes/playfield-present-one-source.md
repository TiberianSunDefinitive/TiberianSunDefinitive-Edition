---
title: Keep playfield presents on one source
category: fix
release: 0.2.0
targets: []
---

When the composite playfield is presented directly, later dirty presents and
window paints use that same upload unless a dialog is open. Dialogs paint onto
the visible surface, so they force that path and stay visible. Without that
exception the playfield upload hid menus that had already opened.
