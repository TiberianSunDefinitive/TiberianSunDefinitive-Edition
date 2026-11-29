---
title: Give each environment its own weather
category: feature
release: 26.11.22
targets:
- type: system
  id: ion-storms
  effect: changed
---

In the GPU world view each of the five environments (Tundra, Taiga, Temperate, Desert and Mutated) now has its own light dusting and its own range of weather on top of the rain, snow, dust storms and ion storms of the weather cycle. Tundra drifts with thin flurries and glinting ice crystals, with ground-hugging spindrift, pale ice fog and rare whiteouts. Taiga has teal spores, cold blue-green valley mist, sleet and heavy wet snow. Temperate has drifting green-gold Tiberium dust and pollen, green dawn mist, light acid drizzle and a rare acid shower with flashes. Desert has ochre dust, heat shimmer by day, dust devils, rare ochre dust storms and dry lightning at dusk and night. The Mutated environment (Firestorm) is the Tiberian Sun-era counterpart of a Tiberium red zone: its air is heavy with Tiberium, a standing dim green haze that darkens the light a little, with drifting green Tiberium spores and rarer blue ones. On top come low toxic yellow-green Tiberium gas that is thickest at dawn, thick Tiberium haze, brief dense spore blooms, crystal dust on the wind and frequent silent ion flickers at night in particular, short of a storm. Ordinary rain falls there too, a regular event: plain water streaks as in the rain of any other land, heavier than the drizzle, falling through the standing haze and roughening the sea. The default is the plain dusting with an occasional mild event; each environment changes at its own pace, and events favour their own time of day. Wind, drizzle and dust from these events also roughen the sea.

The random map generator's Environment choice picks the range (a generated map records it as `[RandomMap] Biome=`). Other maps use Temperate on the temperate theatre and Tundra on the snow theatre. A scenario's `[Weather]` section can set `Environment=` (`Tundra`, `Taiga`, `Temperate`, `Desert` or `Mutated`), pin one event for the whole mission with `Atmosphere=` (for example `Dust devil` or `Ground mist`) and set its strength with `AtmosphereLevel=` (0 to 100, default 60). A mission that pins its own `Type=` or turns the lobby's Active weather off keeps only the dusting. A storm of the weather cycle takes the sky over from these events as it rises. It changes only what is drawn: nothing here touches the game, saves or the network, and every player sees the same class of sky at the same time.
