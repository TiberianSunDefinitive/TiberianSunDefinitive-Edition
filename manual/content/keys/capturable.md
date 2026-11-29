---
key: Capturable
summary: Allows a structure to take the enter cursor and to change hands when an engineer walks in.
see_also: ["system:capture", "Hospital", "Armory"]
when_omitted:
  kind: context-dependent
  note: no, except a Hospital=yes or Armory=yes structure, which is yes.
---

Three paths read it: the engineer's own cursor over a [`Repairable=yes`](/keys/repairable/) structure, the enter cursor every [`Infiltrate=yes`](/keys/infiltrate/) soldier is offered over a non-allied structure, and the capture itself. Because the last of the three is a separate test from the first two, a structure that somehow receives the order without the cursor still refuses to change hands — the engineer is consumed and nothing happens.

The original Civilian Array (`CAARAY`) is `Capturable=no` in the rules. In a campaign mission it is also set back to `no` after the rules are read and before the mission's map is, so only a mission whose own rules set `Capturable=` for it (the map, or a `<mission>.INI` beside it) lets it change hands. Loading a campaign save takes the value from the mission's map again. The capturable Civilian Array of skirmish and multiplayer is a separate type, `CASENSOR`, placed wherever a skirmish or multiplayer map places `CAARAY`.

Two paths bypass it entirely. A structure that undeploys into a vehicle is [captured through the vehicle branch](/systems/capture/#the-vehicle-branch), which tests nothing but the destination. And the skirmish branch that has an engineer damage a structure instead of taking it does not consult the setting either, so `Capturable=no` does not protect a structure from that damage.

A computer house's scan reads it too, as the filter on [a request for capturable structures](/systems/target-selection/#why-a-candidate-is-rejected).
