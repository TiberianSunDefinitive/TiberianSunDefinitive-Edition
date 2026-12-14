# Developer options

A DEVELOPER page in the v2 options screen (main menu Options and the in-game Settings) for judging the strength
of the GPU world view's effects without a rebuild. It is a testing tool: hidden by default, render-only, and with
it switched off every effect draws exactly as shipped.

## Switching it on

Add to `SUN.INI`:

```ini
[Debug]
Developer=yes
```

The code default is `no`. With `yes` the page is listed after ONLINE, in the main menu and in game. The game never
writes `[Debug] Developer`; remove the line or set it to `no` to hide the page and return every effect to 100%.

## Saved values

Every value lives under `[Developer]` in `SUN.INI` and is written when the options screen closes, and only while
`Developer=yes` (a player who never enables the mode gets no section). A missing key reads as its code default.
Scales are held to 0 .. 2.

```ini
[Developer]
FrameStats=no
HtolDemo=no
SunShading=1.0
Lights=1.0
VehicleLights=1.0
LightShadows=1.0
Relief=1.0
Bloom=1.0
FireGlow=1.0
TiberiumGlow=1.0
Water=1.0
CombatEffects=1.0
DamageEffects=1.0
Weather=1.0
ShroudSoftness=1.0
IdleAnimationRate=1.0
WorldScaler=None
WorldSharpen=0
```

The values apply only while `[Debug] Developer=yes`: with the mode off, a `[Developer]` section left in the file
has no effect.

## The page

Sliders run from 0% to 200% in steps of 5% (drag, mouse wheel, or right click for one step down); 100% is the
shipped look. Every change shows on the next frame: the scales are read each frame or when the renderer uploads
its uniforms. Over a running game the settings screen dims the world; the change is visible on return.

### LIGHT AND SHADING

| Slider | Key | What it scales | Where |
|---|---|---|---|
| Sun shading | `SunShading` | The sun and moon shading strength, on top of `[Video] SunShadingStrength` (the two multiply). | `tactical.cpp` Gpu_Sun_State, `shaderfx.cpp` Soil_Light |
| Structure lights and lamps | `Lights` | Building lights (`LightIntensity`), the Tech Center dome, window and blinker lamp flares, light tower pools. | `tactical.cpp` structure light gather |
| Vehicle lights | `VehicleLights` | Head- and taillights and beam pools of vehicles and infantry. | `tactical.cpp` add_unit_glow |
| Light-cast shadows | `LightShadows` | How much of a light a full shadow removes: structure and ground shadows (`GpuLightLook::SHADOW_DEPTH`) and unit shadows (`CAST_DEPTH`). Held to a full shadow, so above 100% only the unit shadows (shipped 85%) can still deepen, to 100% at about 118%. | `gpulight.cpp` GpuLight_Submit |
| Material and normal relief | `Relief` | Normal-map strength of structures, objects, infantry, SHP units and smudges in the light pass and the sprite pass; ground normal strength and tilt (`GROUND_STRENGTH`, `GROUND_RELIEF`); the terrain's luminance relief (`RELIEF_GAIN`, `RELIEF_MAX`); the light and dark groove edges of tracks, tyre marks and footprints. | `gpulight.cpp`, `gpusprite.cpp`, `gputerrain.cpp`, `partsys.cpp` Vfx_Gpu_Groove |
| Bloom and glow | `Bloom` | HDR bloom gain (`BLOOM_GAIN`) and the emissive glow of building windows and signs (`GpuMaterialLook::STRUCTURE[3]`, held to 1, so the glow stops growing at 125%). | `gpulight.cpp` HDR resolve, `gpusprite.cpp` |
| Fire glow | `FireGlow` | Coloured spill light of burning vehicles and structures, Firestorm walls and laser fences. | `tactical.cpp` Gpu_Light_Spill |
| Tiberium glow | `TiberiumGlow` | Tiberium field lights and their spill, silo glow, the Tiberium haze, Tiberium motes, the living Tiberium ground's glow, and the Floater and visceroid lights. | `tactical.cpp`, `gpupost.cpp`, `gpucfx.cpp`, `gputerrain.cpp`, `shaderfx.cpp` |
| Building lamp light | `BuildingLamps` | The light each structure lamp throws on its own building, the ground and neighbours, the soft bloom round every lamp, and the night rim on structure outlines (gpu_lighting.md section 21). 0% turns all three off; the lamp flares stay under Structure lights and lamps. | `tactical.cpp` throw_lamp and Gpu_Sun_State |

### TOOLS

- **Frame stats overlay** (`FrameStats`, default off): bgfx's own statistics overlay, drawn over the whole screen
  including the interface: CPU and GPU frame time, draw calls, view timings. The engine has no frame time overlay of
  its own; this is the renderer's. Off whenever the mode is off.
- **HTOL demo** (`HtolDemo`, default off): loads `HTOL.INI` (Airstrip and HTOL demo aircraft) in Definitive-ruleset
  Skirmish matches only. Off whenever Developer mode is off (unless `[Benchmark] HtolTest=yes` is active) and excluded
  from multiplayer hashes.
- **RESET ALL**: every slider back to 100%. It does not change the frame stats toggle.

### EFFECTS

| Slider | Key | What it scales | Where |
|---|---|---|---|
| Water | `Water` | Wave shading, sky reflection, sheen, sun glints, depth tint (held to 1), caustics, shore foam, and light reflections on water. | `gputerrain.cpp` Water_Fill_Params, `gpulight.cpp` |
| Tracers and impacts | `CombatEffects` | Strength of weapon beams, railguns, sonic waves, plasma, muzzle flashes, tracers, impact glows, blood spray and rings (combat shape kinds BEAM, RAIL, SONIC, PLASMA, MUZZLE, TRACER, GLOW, SPRAY, RING), and every FLASH-list light (muzzle flashes, explosions, laser ends). Also the bullet hit puffs and pock marks that replace the PIFF art. | `gpucfx.cpp` Push, `gpulight.cpp` GpuLight_Add, `damagefx.cpp` Draw_Pocks |
| Damage, blood and repair | `DamageEffects` | Damage marks and the scorch at the spot last struck on vehicles, aircraft and structures, infantry wounding, sparks at red health, blood pools under killed infantry, scorch on struck bridges, repair welding (sparks, glow, light). The sparks and glows also follow Tracers and impacts (TRACER and GLOW kinds), the welding light every FLASH light's scale. | `damagefx.cpp` |
| Weather and fog | `Weather` | The weather grade (its departure from neutral), rain, snow and sand particles, the lightning flash, overcast and fair-weather cloud shadows, and the dust storm fog (held to full). | `gpupost.cpp`, `tactical.cpp` |
| Garrison fire and dust | `GarrisonEffects` | Opacity of a garrisoned structure's window muzzle flashes, its tracer streaks and the dust at its door when soldiers enter or leave. 0% draws none. | `building.cpp` Draw_Garrison_Effects |
| Shroud softness | `ShroudSoftness` | The soft shroud's edge width and haze, on top of `[Video] ShroudFeatherWidth` and `ShroudHaze`. Below 100% the edge may go under the option's 0.5 cell floor, down to 0.1 cell. | `shroudfx.cpp` ShroudFX_Configure |
| Idle animation rate | `IdleAnimationRate` | How often idle vehicle animations start: the gaps between them are divided by the value. 0% starts none; animations already playing finish. `[Video] VehicleIdleAnimations` still decides which play. | `idleanim.cpp` Try_Start |

A shape kind or light can sit in only one group. The GLOW kind also carries a few non-combat glows (the EM pulse
ball's ground glow, for example); they follow Tracers and impacts.

### Page 2: EXPERIMENTAL ZOOM FILTERS

The footer's **PAGE 1 / 2** button switches the Developer section to its second page (added in wave 2700, lane
scale-2204, from the owner's answer "Ship all with demos shown in the menu. Default pixel art. (Dev menu)").

| Row | Key | What it does | Where |
|---|---|---|---|
| > Experimental | `WorldScaler` (by name, default `None`) | The zoomed battlefield's experimental filter: Pixel AA, Catmull-Rom, Lanczos2, both kernels on vehicles only, xBR-lv2, xBR-lv2 no-blend, xBR + anti-dither, xBRZ, HQ2x, HQ4x. | `worldfilter.h`, `bgfxbackend.cpp` Submit_World_Filter |
| Zoom sharpening | `WorldSharpen` (0 .. 100 %, steps of 10, default 0) | Contrast-adaptive sharpening of the zoomed battlefield's texels (with Off, Pixel AA and the two kernels). | `shaders/fs_wscale.sc` |

Both act only while the camera zoom magnifies the battlefield and only while Developer mode is on
(`Dev_World_Scaler` / `Dev_World_Sharpen` in `devoptions.h`, read in `video.cpp` Zoom_Send); with the mode off a
`[Developer]` value has no effect, like every other value here. The Video page's **Scale filter** row is unchanged
(default Pixel art). They were `[Video] WorldScaler` / `WorldSharpen` on the Video page in the never-released lane
build; those keys are no longer read.

**FILTER DEMO**: the right column always shows the chosen filter's demo picture beside Off's (with None
chosen, Off's picture alone; the chooser is a cycler, so the value it shows is the chosen one): the same 640x400 piece of a game capture at 2x zoom (G_CANYON, a vehicle and its ground),
made by the real shader with that filter on. The pictures are loose files `Shell\ZOOMDEMO_<WorldScaler name>.PNG`
(`zoomdemo.cpp`, `WorldFilter::Demo_File`); a missing file shows its name in the pane. They are drawn at their true
size at 3840x2160 and area-averaged below that. The shell is a CPU canvas, so the demo is baked, not drawn live by
the shader.

## Limits

- Made for the GPU world view. Where the classic CPU view shares the code, it follows too: structure and vehicle
  lights, cloud shadows and dust fog, and the shroud edge.
- No shader changed: every scale is applied to a value the CPU already uploads, so the look constants in
  `gpulight.h`, `gpumaterial.h`, `gputerrain.h` and `shaderfx.h` keep their shipped values.
- Not covered: per-weapon flash sizes, the waterfall and mist effects, foliage and vein effects (`spritefx.h`),
  cloaking (`GpuCloakLook`), wet-surface films, the day and night grade.

## Determinism

Render-only. The settings are kept in `DevOptionsType` (`devoptions.h`), outside `OptionsClass`, which is
written raw into `RECORD.BIN`. Nothing reads them in the simulation, the CRC, saves or network packets. The idle
animation rate changes only which wall-clock slot an animation starts in; idle animations are a drawing offset.
