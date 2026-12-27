---
key: Official
scope: multiplayer-maps
label: Multiplayer map provenance
see_also: ["Name"]
when_omitted:
  kind: value
  value: "no"
---

Loose `.mpr` files sitting in the game directory are scanned whenever the multiplayer map list is rebuilt, and this flag travels with the map into the [classic network lobby](/systems/cncnet-lobby/#classic-network-lobby), where the host sends it to the guests along with the rest of the game options. What it decides is whether a guest who does not already hold the map may fetch it from the host.

A guest missing a map marked `yes` does not ask for it. The guest cannot accept the game and reads "Unable to play; scenario not found." A map left unmarked is transferred from the host instead.

The generated random map is exempt from the refusal whatever the flag says, and maps packaged inside a `.pkt` list count as official without consulting any setting.
