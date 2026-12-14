---
key: PrerequisitesRevoke
scope: global-rules
label: "Losing a prerequisite takes the item away"
see_also: [Prerequisite, "system:production"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[General]`. With it on, a human player who no longer owns any structure an item needs (its [`Prerequisite`](/keys/prerequisite/) list) loses that item: the cameo leaves the sidebar and the command bar, a new order for it is refused, queued orders leave the queue, and the item in production, or a finished structure waiting for placement, is cancelled with its money returned. Destroyed, sold or captured makes no difference, owning one structure of the type is enough, and building it again brings the items back. Units and structures that already exist are kept, and an offline or unpowered structure still counts as owned. Computer houses build without prerequisites as before. With `no`, every item stays on offer after the loss, as in the original game. It changes the simulation, so every player in a match needs the same rules.
