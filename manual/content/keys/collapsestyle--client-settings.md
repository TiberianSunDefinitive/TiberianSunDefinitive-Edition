---
key: CollapseStyle
scope: client-settings
label: "Collapse style"
when_omitted:
  kind: value
  value: "Crush"
---

Read from `[Video]`, in the GPU world view, as `Crush`, `Fall` or `Classic`; any other text reads as `Crush`. It picks how a destroyed structure's body breaks while `BuildingCollapse` is on. `Crush` folds the walls floor by floor and brings the roof down onto them, `Fall` drops the walls outward and the roof inside, and `Classic` keeps the upright slabs that sink into the footprint. The smoke, fire, debris and lights are the same in every style. It changes only what is drawn. The options row "Collapse style" (Video page 2, Animation and Destruction) writes it back to `sun.ini`.
