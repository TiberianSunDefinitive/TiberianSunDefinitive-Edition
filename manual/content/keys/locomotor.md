---
key: Locomotor
summary: The class identifier of the locomotion object created to move each instance of the type.
when_omitted:
  kind: value
  value: "{4A582747-9839-11D1-B709-00A024DDAFD1}"
  note: The teleport locomotor. No stock type names this identifier, and the only stock type that leaves the key out is the crate-goodie `BASEUNIT` shell.
---

The value is a class identifier written in the usual braced form. One locomotion object of the named class is created for each aircraft, infantry and vehicle instance as that instance is created, and everything about how the object travels — whether it drives, walks, hovers, flies, burrows, sails or steps — follows from which class that is. [Locomotion and piggybacking](/internals/locomotion/) explains how a runtime instance can be moved by a different locomotor than its type names (such as the internal `Leap` locomotor `{7C1D5E30-2B4F-4A61-9E8D-5F3A2C7B1D04}` borrowed temporarily for cliff leaps). Thirteen unit-type classes are registered:

| Identifier | Movement |
| --- | --- |
| `{4A582741-9839-11D1-B709-00A024DDAFD1}` | Drive — wheeled and tracked ground travel along cell tracks |
| `{4A58274B-9839-11D1-B709-00A024DDAFD1}` | Wheeled — wheeled ground travel that drives curves through the cells of its route, cutting corners on an arc |
| `{4A58274C-9839-11D1-B709-00A024DDAFD1}` | Motorcycle — the Wheeled locomotor for a two-wheeler that never backs up and pivots about its front wheel |
| `{4A582742-9839-11D1-B709-00A024DDAFD1}` | Hover — a cushion that slews about far more freely than a tracked hull |
| `{4A582743-9839-11D1-B709-00A024DDAFD1}` | Tunnel — burrows out of sight and travels underground |
| `{4A582744-9839-11D1-B709-00A024DDAFD1}` | Walk — infantry |
| `{4A582745-9839-11D1-B709-00A024DDAFD1}` | Ballistic — the falling [drop pod](/systems/drop-pods/) |
| `{4A582746-9839-11D1-B709-00A024DDAFD1}` | Flyer — aircraft |
| `{4A582747-9839-11D1-B709-00A024DDAFD1}` | Teleport |
| `{55D141B8-DB94-11D1-AC98-006008055BB5}` | Mech — the striding walk of the stock Titan and Juggernaut |
| `{92612C46-F71F-11D1-AC9F-006008055BB5}` | Jumpjet — powered hover flight run from `[JumpjetControls]` |
| `{3DC0B295-6546-11D3-80B0-00902792494C}` | Levitate — the stock jellyfish |
| `{2BEA74E1-7CCA-11D3-BE14-00104B62A16C}` | Ship — water-only naval vessels that sail strictly on water and pass under intact bridges |

Setting `{2BEA74E1-7CCA-11D3-BE14-00104B62A16C}` on a vehicle type defaults omitted [`SpeedType`](/keys/speedtype/) to `Float` and omitted [`MovementZone`](/keys/movementzone/) to `Water`. Under the Definitive ruleset, the Attack Cycle (`BIKE`) defaults to `Motorcycle` (`{4A58274C-9839-11D1-B709-00A024DDAFD1}`), and the Attack Buggy (`BGGY`) and civilian wheeled vehicles (`TRUCKA`, `TRUCKB`, `BUS`, `PICK`, `CAR`, `WINI`) default to `Wheeled` (`{4A58274B-9839-11D1-B709-00A024DDAFD1}`) after rules loading unless a game-mode overlay or scenario file sets another locomotor from `Drive`; Classic and CnCNet rulesets disable car mode and run `Drive` turning for both. A BuildingType never creates a locomotor, so the setting is inert in a building's section. A reinforcement chain compares the stored identifier without creating anything: the chain burrows onto the map only if every member of it names the tunnel locomotor, and one member that does not disqualifies the whole chain. A vehicle leaving a war factory is sorted by the locomotor it is actually using — a `Drive`, `Wheeled` or `Motorcycle` locomotor is forced onto the exit track, a tunnel locomotor is given a temporary drive locomotor piggybacked on top of it to get clear of the door, a ship or `Float` vessel picks the first passable water cell in `ExitList`, and anything else is simply given a destination three cells east and one south.

Text that is not a legal identifier is discarded and the previous value stays in force.

:::danger[An identifier that names no registered class crashes the game]
The identifier is handed straight to the object factory as the aircraft, infantry or vehicle is being constructed, and neither the factory's answer nor the resulting pointer is tested before the object is linked to it. A well-formed identifier that matches none of the registered classes above therefore brings the game down as the first instance of that type is created — which, for a type the computer or a map places, happens while the scenario is still loading.
:::
