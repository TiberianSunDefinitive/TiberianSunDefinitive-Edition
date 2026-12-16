---
key: VoiceDeploy
summary: The responses an object speaks when the player gives it a deploy order.
see_also: [VoiceMove, VoiceSelect, VoiceEnter]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[MYTANK] ; a UnitType registered in [VehicleTypes]
VoiceDeploy=MYTANK_Deploy1,MYTANK_Deploy2 ; sound IDs registered in SOUND.INI
```

The order is the one that deploys an object where it stands or unloads its passengers. One entry is picked at random. A type that leaves the key out answers the order with [`VoiceMove`](/keys/voicemove/), as every type does without it. Names are matched and picked as [`VoiceSelect`](/keys/voiceselect/) describes.
