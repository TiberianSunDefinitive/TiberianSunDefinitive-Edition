# Wind direction

The fixed compass arrow beside the match timer points downwind with map north at the top. East points right on the compass and down-right on the isometric terrain. The clock tooltip spells this out as WIND TO E.

With weather enabled, the wind starts at the map's [General] WindDirection (0 north through 7 northwest, clockwise). Missing or invalid values default to east. Every 90 game seconds it reaches a new heading within 90 degrees of that prevailing direction. With weather disabled it holds the starting direction.

Rain, snow, vehicle exhaust and damage trails follow the smooth turn. Exhaust picks up the wind over eight frames. Smoke and gas particles use the nearest of eight directions. For 26.12.18, merge the six [wind settings](weather-wind.ini) into the matching sections of rules.ini on every peer. They set WindEffect=1 for formation, damage and dissipation. The cloud damages occupants of its current cell as it drifts. Gas and smoke now use their respective particle motion handlers. The heading comes from the weather seed and simulation frame. No additional save data or random draws are needed. Particle paths can differ from earlier builds, so use matching builds for multiplayer and replays.

For a visual check, use [Benchmark] VeinholeWake=45 on Seismic and watch cell 113,93. The benchmark applies one point of damage to each live Veinhole above one health at the chosen frame.

## Multiplayer check

Run the isolated two-peer soak on seismic.map with -WeatherTrace -VeinholeWake 530 -Frames 3800 -Seed 12408 -AIPlayers 0 -SettingsExtra Weather=yes. With both test options set, the soak runs tools/netsoak/compare_weather.py after the simulation checksum comparison. This case exercises a natural change from clear skies to rain.

The trace compares weather levels, daylight, wind heading and gas records on both peers. The clock advances before the trace, so positions on frame N reflect the heading from N minus one. The check subtracts each cloud's own drift from its displacement and requires a damaging cloud to survive a heading change. It counts stationary final samples separately when a cloud disappears on the following tick. Individual cosmetic particles use local rendering state.
