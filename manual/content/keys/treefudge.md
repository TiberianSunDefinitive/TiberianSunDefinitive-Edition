---
key: TreeFudge
summary: Whether the crystal stages of trees keep their vertical draw offset.
see_also: [YDrawFudge]
when_omitted:
  kind: value
  value: "yes"
  note: Every tree is drawn with the offset of its type.
---

The supplied rules lift the crystal stage of each tree, `TREE01TC` to `TREE25TC`, by twelve pixels with [`YDrawFudge`](/keys/ydrawfudge/), because the pictures of Temperate and Snow need it. A theater whose art stands all stages of a tree on the same foot point sets `no`; those types are then drawn without the offset, so a tree does not hop when it turns to crystal. Of the supplied theaters only the Pacific Northwest does.

Only drawing changes. Other terrain objects are not affected.
