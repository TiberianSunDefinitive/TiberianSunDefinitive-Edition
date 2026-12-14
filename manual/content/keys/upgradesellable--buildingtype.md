---
key: UpgradeSellable
scope: buildingtype
label: "Upgrades sold alone"
see_also: [UpgradeSell]
when_omitted:
  kind: value
  value: "no"
---

Read from a building type's own section. With `yes` and [`[General] UpgradeSell=yes`](/keys/upgradesell/), one installed upgrade of this host can be sold alone in sell mode. The Definitive rules set it on the Upgrade Center (`GAPLUG`) and the Component Tower (`GACTWR`); the power plant's turbines are still sold only with the plant. It is not kept in a saved game: it is read from the rules again when a game is loaded.
