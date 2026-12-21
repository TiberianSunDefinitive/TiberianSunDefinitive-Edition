---
key: CameraZoomStart
summary: "The zoom the camera starts at."
see_also: ["CameraZoom"]
when_omitted:
  kind: value
  value: "0"
---

Read from `[Options]` as 0 to 4. 0 chooses automatically (1.5x on a frame at least 2160 pixels high, otherwise 1x); 1 to 4 are 1x, 1.25x, 1.5x and 2x. When `[StartDelivery] Enabled=yes` opens a skirmish or network match by transport, a player starts at 2x over their starting position (or stays at 2x when `CameraZoomStart` is 4) and glides back to this zoom once orders open, unless they zoom manually first.
