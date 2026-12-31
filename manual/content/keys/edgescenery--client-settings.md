---
key: EdgeScenery
scope: client-settings
label: "Land beyond the edge"
see_also: ["system:gpu-world-view"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the GPU world view. With `yes`, a map that has land beyond its playable area ([`[Map] EdgeScenery`](/keys/edgescenery/#scope-scenarios)) shows it: the view scrolls some cells past the edge, over the land that lies there. With `no`, every map ends in the black border at its playable area. It changes only what is drawn and how far the view scrolls. The options row "Land beyond the edge" (Video page 2, World and Effects) writes it back to `sun.ini`.
