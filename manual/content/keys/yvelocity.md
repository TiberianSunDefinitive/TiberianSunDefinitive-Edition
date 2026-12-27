---
key: YVelocity
summary: The other horizontal axis of the spread of speeds a spark is thrown at.
see_also: ["XVelocity", "MinZVelocity", "ZVelocityRange", "BehavesLike"]
when_omitted:
  kind: value
  value: "1"
---

The second horizontal axis, and the counterpart of [`XVelocity`](/keys/xvelocity/), which covers how the three axis settings together fix a spark's speed and direction, what the holding system adds to them, and which behaviors read them. Setting the two horizontal axes apart makes a burst spread further along one of them than the other; the stock spark types keep them equal. A figure of `0` or `1` gives a spark no speed of its own along this axis.
