---
title: CloakStop makes a moving unit decloak
category: fix
release: 26.11.1
targets: []
---

A unit with `CloakStop=yes` that is already cloaked now drops its cloak when it starts to move, as the key describes. Before, only recloaking was held back. This changes the simulation under the Definitive rules.
