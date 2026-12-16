---
key: VoiceCapture
summary: The responses an object speaks when the player gives it a capture order.
see_also: [VoiceMove, VoiceSelect, VoiceEnter]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[MYTANK] ; a UnitType registered in [VehicleTypes]
VoiceCapture=MYTANK_Capture1,MYTANK_Capture2 ; sound IDs registered in SOUND.INI
```

The player hears it from the selected object that answers when the order is to capture a structure. One entry is picked at random. A type that leaves the key out answers the order with [`VoiceMove`](/keys/voicemove/), as every type does without it. Names are matched and picked as [`VoiceSelect`](/keys/voiceselect/) describes.
