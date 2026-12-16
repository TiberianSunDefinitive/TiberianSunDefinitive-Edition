---
key: VoiceEnter
summary: The responses an object speaks when the player gives it an enter order.
see_also: [VoiceMove, VoiceSelect, VoiceCapture]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[MYTANK] ; a UnitType registered in [VehicleTypes]
VoiceEnter=MYTANK_Enter1,MYTANK_Enter2 ; sound IDs registered in SOUND.INI
```

The order covers boarding a transport and going to a structure that takes the object in, such as a service depot or a helipad. One entry is picked at random. A type that leaves the key out answers the order with [`VoiceMove`](/keys/voicemove/), as every type does without it. Names are matched and picked as [`VoiceSelect`](/keys/voiceselect/) describes.
