---
key: SoftTerrain
summary: "Whether sloped ground and craters are rounded into smoother surfaces without changing cliffs or gameplay."
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the GPU world view's true-colour look. Slopes and craters render as a 4x4 sub-cell mesh with smooth normals and animated slump transitions while keeping stock ramp textures, contrast, and cliff faces intact. It changes only what is drawn and does not affect saves, replays, or multiplayer sync. The options row "Soft terrain slopes" (Video page 1, World and Effects) writes it back to `sun.ini`.
