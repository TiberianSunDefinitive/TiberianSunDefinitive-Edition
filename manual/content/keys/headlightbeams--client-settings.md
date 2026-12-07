---
key: HeadlightBeams
scope: client-settings
label: Headlight beams
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the GPU world view. With it on, the headlights of supported wheeled, tracked, and hover vehicles (`APC`, `HVR`, `BGGY`, `TTNK`, `PICK`, `CAR`, `WINI`, `BUS`, `TRUCKA`, `TRUCKB`, `TDJEEP`, `TDM113`, `MCV`, `NMCV`, and `REPAIR`) show a soft, wide glow on the ground from under the lamps out to the pool of light ahead of the vehicle, at night and in storm darkness only. The glow turns with the hull, fades with the lamps when the vehicle stops, and is not drawn where the pool lies in shroud or fog. The options screen row "Headlight beams" writes it back to `sun.ini`.
