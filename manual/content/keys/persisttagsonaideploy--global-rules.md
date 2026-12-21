---
key: PersistTagsOnAIDeploy
scope: global-rules
summary: "Transfers a deploying vehicle's trigger tag to the resulting building before `Stun()` runs."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, tag ownership moves to the building right after `Unlimbo()` succeeds and before `Stun()`, keeping `AttachCount` balanced. Failed deployments retain the tag on the vehicle.
