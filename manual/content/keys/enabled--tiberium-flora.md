---
key: Enabled
scope: tiberium-flora
label: Tiberium flora
summary: Lets Tiberium sicken and crystallize the trees near it.
when_omitted:
  kind: value
  value: "yes"
---

Read from `[TiberiumFlora]` in `rules.ini`. With `no`, terrain objects gather no Tiberium exposure and never change, and the other keys of the section do nothing.

The game changes trees and plants only on a map of a theater whose control file has an [`[Undergrowth]`](/formats/theater-control/#undergrowth) section, as Pacific Northwest has. There Tiberium changes them up to their crystallized stage and no further: none of them adds exposure to itself, seeds Tiberium or becomes a blossom tree. In the other theaters the trees stay as they are.
