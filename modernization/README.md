# modernization

Engine modernization library, public build helpers, and technical documentation for the modernized Tiberian Sun engine
in this repository:

- `include/` and `src/` — modernization library compiled directly into the engine target (`OpenTSModernization`)
- `docs/` — public technical documentation, feature specifications, and the upstream OpenTS port log
- `tools/build_shaders.ps1` — Windows helper script to compile the bgfx `.sc` shaders under `code/shaders/`
- `tools/discord_bridge/` — standalone CMake source and build helper for the optional Discord Social SDK bridge

Not included here: internal development scripts, asset extraction/baking pipelines, build output,
third-party tool folders and model files, original game data, and large audio or art sets.

This is a modified version of OpenTS; see `LICENSE.md`, `THIRD_PARTY_NOTICES.md` and `ACKNOWLEDGEMENTS.md` at the root.
