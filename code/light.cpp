/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "light.h"

#include "_map.h"
#include "_tactica.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "crc.h"
#include "globals.h"
#include "ion.h"
#include "isotype.h"
#include "lightcalc.h"
#include "lightcon.h"
#include "map.h"
#include "savestream.h"
#include "scenario.h"
#include "sun.h"
#include "tactical.h"
#include "terrain.h"
#include "terrainlight.h"
#include "theatertraits.h"
#include "tracker.h"
#include "vector.h"
#include "viewdiag.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <emmintrin.h>


DynamicVectorClass<LightSourceClass *> LightSources;
DynamicVectorClass<LightSourceClass::PendingCellClass *> LightSourceClass::PendingCells;
DynamicVectorClass<DynamicPointLightRec> LightSourceClass::DynamicLights;

bool LightSourceClass::Recalc = true;

WeatherIlluminationType LightSourceClass::CurrentWeather = WEATHER_ILLUM_CLEAR;
WeatherIlluminationType LightSourceClass::PreviousWeather = WEATHER_ILLUM_CLEAR;
float LightSourceClass::SmoothAmbient = 100.0f;
float LightSourceClass::TargetAmbient = 100.0f;
float LightSourceClass::SmoothRedTint = 1.0f;
float LightSourceClass::SmoothGreenTint = 1.0f;
float LightSourceClass::SmoothBlueTint = 1.0f;
float LightSourceClass::TargetRedTint = 1.0f;
float LightSourceClass::TargetGreenTint = 1.0f;
float LightSourceClass::TargetBlueTint = 1.0f;
float LightSourceClass::LightningFlash = 0.0f;
int LightSourceClass::LightningDecayFrames = 0;
unsigned long LightSourceClass::LightingFrames = 0;
int LightSourceClass::LastLightingUpdateFrame = -1;
bool LightSourceClass::ScenarioBaselineCaptured = false;
int LightSourceClass::ScenarioBaseRedTint = 100;
int LightSourceClass::ScenarioBaseGreenTint = 100;
int LightSourceClass::ScenarioBaseBlueTint = 100;
bool LightSourceClass::DynamicWeatherActive = false;


struct EnabledLightRec
{
	int X;
	int Y;
	int Visibility;
	int Intensity;
	int RedTint;
	int GreenTint;
	int BlueTint;
	LightFalloffType Falloff;
	bool IsGpu3DLight;
	bool IsNegative;
};

static DynamicVectorClass<EnabledLightRec> EnabledLights;
static DynamicVectorClass<TerrainClass *> NightTerrain;
static unsigned char PendingQueued[MAP_CELL_TOTAL];
static bool HasNegativeLights = false;
static bool HasCellBaseLights = false;


static inline bool Is_Negative_Light_Rec(EnabledLightRec const & rec)
{
	return rec.IsNegative;
}


/// Marks the lights that shine by night only: terrain lamps/plants (all where the theatre has IsNightLamps, living
/// plants anywhere) and visible positive-tint buildings where IsNightLamps is set, and lists the night terrain objects.
static bool Mark_Night_Lights(void)
{
	NightTerrain.Clear();
	for (int i = 0; i < LightSources.Count(); i++) {
		if (LightSources[i] != NULL) {
			LightSources[i]->IsNightLight = false;
		}
	}
	bool on = false;
	if (Scen != NULL && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_NIGHT_LAMPS) == 0) {
		bool const all = Theater_Traits(Scen->Theater).IsNightLamps;
		for (int i = 0; i < Terrains.Count(); i++) {
			TerrainClass * terrain = Terrains[i];
			if (terrain != NULL && terrain->Light_Source() != NULL && (all || terrain->Class->Is_Living())) {
				on = true;
				terrain->Light_Source()->IsNightLight = true;
				if (terrain->Light_Source()->Is_Enabled()) {
					NightTerrain.Add(terrain);
				}
			}
		}
		if (all) {
			for (int i = 0; i < Buildings.Count(); i++) {
				BuildingClass * b = Buildings[i];
				if (b != NULL && b->Class != NULL && b->LightSource != NULL
					&& TerrainLight::Is_Night_Building_Light(true, b->Class->IsInvisibleInGame,
						b->LightSource->Intensity, b->LightSource->RedTint, b->LightSource->GreenTint, b->LightSource->BlueTint)) {
					on = true;
					b->LightSource->IsNightLight = true;
				}
			}
		}
	}
	return(on);
}


static void Refresh_Enabled_Lights_Internal(void)
{
	EnabledLights.Clear();
	HasNegativeLights = false;
	HasCellBaseLights = false;
	int const night = Mark_Night_Lights() ? IonStormClass::Night_Lamp_Level() : 0;
	for (int i = 0; i < LightSources.Count(); i++) {
		LightSourceClass * light = LightSources[i];
		if (light != NULL && light->Is_Enabled() && light->Visibility > 0) {
			if (light->IsNightLight && night <= 0) {
				continue;
			}
			EnabledLightRec rec;
			rec.X = light->Position.X;
			rec.Y = light->Position.Y;
			rec.Visibility = light->Visibility;
			rec.Intensity = light->Intensity;
			rec.RedTint = light->RedTint;
			rec.GreenTint = light->GreenTint;
			rec.BlueTint = light->BlueTint;
			rec.Falloff = light->Falloff;
			rec.IsGpu3DLight = light->IsGpu3DLight;
			bool const is_neg = rec.Intensity <= 0 || rec.RedTint < 0 || rec.GreenTint < 0 || rec.BlueTint < 0;
			rec.IsNegative = is_neg;
			if (light->IsNightLight) {
				rec.Intensity = rec.Intensity * night / TerrainLight::FULL_NIGHT;
				rec.RedTint = rec.RedTint * night / TerrainLight::FULL_NIGHT;
				rec.GreenTint = rec.GreenTint * night / TerrainLight::FULL_NIGHT;
				rec.BlueTint = rec.BlueTint * night / TerrainLight::FULL_NIGHT;
			}
			if (is_neg) {
				HasNegativeLights = true;
			}
			if (!rec.IsGpu3DLight || is_neg) {
				HasCellBaseLights = true;
			}
			EnabledLights.Add(rec);
		}
	}
}


static int Cell_Index(Cell const & cell)
{
	return(cell.X + cell.Y * MAP_CELL_W);
}


static inline int Calculate_Falloff(int dist, int visibility, LightFalloffType falloff)
{
	if (visibility <= 0 || dist >= visibility) {
		return 0;
	}
	if (dist <= 0) {
		return NORMAL_LIGHT;
	}

	float const d = std::clamp(static_cast<float>(dist) / static_cast<float>(visibility), 0.0f, 1.0f);
	float factor = 0.0f;

	switch (falloff) {
		case FALLOFF_LINEAR:
			factor = 1.0f - d;
			break;

		case FALLOFF_SMOOTHSTEP: {
			float const t = 1.0f - d;
			factor = t * t * (3.0f - 2.0f * t);
			break;
		}

		case FALLOFF_INVERSE_SQUARE:
		default: {
			// Windowed smooth inverse-square attenuation: clamp(1 - (d/r)^4, 0, 1)^2 / (1 + 2*(d/r)^2)
			// Produces a rich inverse-square core with C1-continuous zero-slope feathering at d=0 and d=r,
			// eliminating Mach bands and harsh outer cutoff rings.
			float const d2 = d * d;
			float const window = std::max(0.0f, 1.0f - d2 * d2);
			factor = (window * window) / (1.0f + 2.0f * d2);
			break;
		}
	}

	return static_cast<int>(factor * static_cast<float>(NORMAL_LIGHT) + 0.5f);
}


static void Contribute_Light(EnabledLightRec const & light, int dist, int & ambient, int & red_tint, int & green_tint, int & blue_tint)
{
	long long const num = Calculate_Falloff(dist, light.Visibility, light.Falloff);
	ambient += static_cast<int>((num * static_cast<long long>(light.Intensity)) / NORMAL_LIGHT);
	red_tint += static_cast<int>((num * static_cast<long long>(light.RedTint)) / NORMAL_LIGHT);
	green_tint += static_cast<int>((num * static_cast<long long>(light.GreenTint)) / NORMAL_LIGHT);
	blue_tint += static_cast<int>((num * static_cast<long long>(light.BlueTint)) / NORMAL_LIGHT);
}


/// <summary>
/// Creates a light source at the location specified.
/// The light is listed with the other light sources but starts out switched off; call
/// Enable on it once it is ready to contribute to the scene.
/// </summary>
/// <param name="visibility">The distance, in leptons, that the light reaches.</param>
/// <param name="intensity">The strength of the light at its center.</param>
LightSourceClass::LightSourceClass(Coord coord, int visibility, int intensity, int red, int green, int blue, LightFalloffType falloff) :
	BASECLASS(),
	Intensity(intensity),
	RedTint(red),
	GreenTint(green),
	BlueTint(blue),
	Position(coord),
	Visibility(visibility),
	Falloff(falloff),
	IsEnabled(false),
	IsGpu3DLight(false),
	IsNightLight(false)
{
	LightSources.Add(this);
}


/// <summary>
/// Creates a blank light source.
/// The light has no position, no tint and is switched off, but it is already listed
/// with the other light sources so that it will be processed along with them.
/// </summary>
LightSourceClass::LightSourceClass(void) :
	BASECLASS(),
	Intensity(0),
	RedTint(0),
	GreenTint(0),
	BlueTint(0),
	Position(COORD_NONE),
	Visibility(0),
	Falloff(FALLOFF_INVERSE_SQUARE),
	IsEnabled(false),
	IsGpu3DLight(false),
	IsNightLight(false)
{
	LightSources.Add(this);
}


/// <summary>
/// Removes this light source from the game.
/// The light is switched off so that the cells it was tinting revert to normal, it
/// leaves the global light list, and anything still pointing at it is notified.
/// </summary>
LightSourceClass::~LightSourceClass(void)
{
	if (IsEnabled) {
		Disable(false);
	}
	Detach_This_From_All(this);
	LightSources.Delete(this);
}


/// <summary>
/// Destroys every light source in the game.
/// This routine is used when tearing a scenario down. Cell recalculation is held off
/// while the lights go away, so the map is not rebuilt once for every light removed.
/// </summary>
void LightSourceClass::Reset(void)
{
	Recalc = false;

	while (LightSources.Count() != 0) {
		delete LightSources[0];
	}

	for (int i = 0; i < PendingCells.Count(); i++) {
		delete PendingCells[i];
	}
	PendingCells.Clear();
	std::memset(PendingQueued, 0, sizeof(PendingQueued));
	EnabledLights.Clear();
	NightTerrain.Clear();
	HasNegativeLights = false;
	DynamicLights.Clear();

	CurrentWeather = WEATHER_ILLUM_CLEAR;
	PreviousWeather = WEATHER_ILLUM_CLEAR;
	SmoothAmbient = 100.0f;
	TargetAmbient = 100.0f;
	SmoothRedTint = 1.0f;
	SmoothGreenTint = 1.0f;
	SmoothBlueTint = 1.0f;
	TargetRedTint = 1.0f;
	TargetGreenTint = 1.0f;
	TargetBlueTint = 1.0f;
	LightningFlash = 0.0f;
	LightningDecayFrames = 0;
	LightingFrames = 0;
	LastLightingUpdateFrame = -1;
	ScenarioBaselineCaptured = false;
	ScenarioBaseRedTint = 100;
	ScenarioBaseGreenTint = 100;
	ScenarioBaseBlueTint = 100;
	DynamicWeatherActive = false;

	Recalc = true;
}


/// <summary>
/// Rebuilds the enabled-light cache and every cell drawer from the lights that are on.
/// A map reload and a save load leave that cache empty even when the lights still exist,
/// so the ground and the objects on it go back to ambient until this runs.
/// </summary>
void LightSourceClass::Relight_Map(void)
{
	Refresh_Enabled_Lights_Internal();

	/*
	 * Most cells lie outside the reach of every light, and there the height alone settles the result: the first
	 * cell of a height works it out and the others take it over. The day light runs this pass every 45 frames, and
	 * a large map has 460,000 cells. The cells within reach are marked by a square one cell wider than the light.
	 */
	static std::vector<unsigned char> _reached;
	_reached.assign(MAP_CELL_TOTAL, 0);
	for (int i = 0; i < EnabledLights.Count(); i++) {
		EnabledLightRec const & light = EnabledLights[i];
		long long const reach = static_cast<long long>(light.Visibility) + CELL_LEPTON;
		int const x0 = static_cast<int>(std::clamp<long long>((light.X - reach) / CELL_LEPTON - 1, 0, MAP_CELL_W - 1));
		int const x1 = static_cast<int>(std::clamp<long long>((light.X + reach) / CELL_LEPTON + 1, 0, MAP_CELL_W - 1));
		int const y0 = static_cast<int>(std::clamp<long long>((light.Y - reach) / CELL_LEPTON - 1, 0, MAP_CELL_H - 1));
		int const y1 = static_cast<int>(std::clamp<long long>((light.Y + reach) / CELL_LEPTON + 1, 0, MAP_CELL_H - 1));
		for (int y = y0; y <= y1; y++) {
			std::memset(&_reached[Cell_Index(Cell(x0, y))], 1, static_cast<size_t>(x1 - x0 + 1));
		}
	}

	CellClass const * models[64] = {};
	Map.For_Each_Cell([&models](CellClass & cell) {
		int const height = cell.Height;
		int const index = Cell_Index(cell.CellID);
		if (index <= 0 || index >= MAP_CELL_TOTAL || _reached[index] != 0 || height < 0 || height >= static_cast<int>(ARRAY_SIZE(models))) {
			cell.Init_Drawer();
		} else if (models[height] == NULL) {
			cell.Init_Drawer();
			models[height] = &cell;
		} else {
			cell.Init_Drawer_As(*models[height]);
		}
	});

	Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
}


/// <summary>
/// Turns this light source on.
/// The cells within reach are rebuilt so that the light's tint shows up. Pass true
/// to queue them instead. Enabling a light that is already on does nothing.
/// </summary>
/// <param name="defer">Should the affected cells be queued rather than updated here?</param>
void LightSourceClass::Enable(bool defer)
{
	if (!IsEnabled) {
		IsEnabled = true;
		Refresh_Enabled_Lights_Internal();
		Recalculate_Affected_Cells(defer);
	}
}


/// <summary>
/// Turns this light source off.
/// The cells the light was reaching are rebuilt so that its contribution disappears.
/// Pass true to queue them instead. Disabling a light that is already off does nothing.
/// </summary>
/// <param name="defer">Should the affected cells be queued rather than updated here?</param>
void LightSourceClass::Disable(bool defer)
{
	if (IsEnabled) {
		IsEnabled = false;
		Refresh_Enabled_Lights_Internal();
		Recalculate_Affected_Cells(defer);
	}
}


/// <summary>
/// Rebuilds the drawers of the cells this light reaches.
/// Every cell within the light's visibility is given a fresh drawer so that this
/// source's tint is either taken into account or dropped, and the tactical map is
/// flagged for a redraw.
/// </summary>
/// <param name="defer">Should the affected cells be queued rather than updated here?</param>
void LightSourceClass::Recalculate_Affected_Cells(bool defer)
{
	if (Recalc) {
		Cell center = Position.As_Cell();
		int radius = Visibility / CELL_LEPTON + 1;
		long long vis_sq = (long long)Visibility * (long long)Visibility;

		for (int y = -radius; y <= radius; y++) {
			for (int x = -radius; x <= radius; x++) {
				Cell test_cell = center + Cell(x, y);
				if (test_cell.X >= 0 && test_cell.X < MAP_CELL_W && test_cell.Y >= 0 && test_cell.Y < MAP_CELL_H && Map.Is_Valid(test_cell)) {
					Coord cell_coord = test_cell.As_Coord();
					long long dx = cell_coord.X - Position.X;
					long long dy = cell_coord.Y - Position.Y;
					if (dx * dx + dy * dy <= vis_sq) {
						if (defer) {
							int idx = Cell_Index(test_cell);
							if ((unsigned)idx < MAP_CELL_TOTAL && PendingQueued[idx] == 0) {
								PendingQueued[idx] = 1;
								PendingCells.Add(new PendingCellClass(test_cell));
							}
						} else {
							Map[test_cell].Init_Drawer();
							int idx = Cell_Index(test_cell);
							if ((unsigned)idx < MAP_CELL_TOTAL && PendingQueued[idx] != 0) {
								PendingQueued[idx] = 0;
								for (int i = PendingCells.Count() - 1; i >= 0; i--) {
									if (PendingCells[i]->CellID == test_cell) {
										delete PendingCells[i];
										PendingCells.Delete_Index(i);
										break;
									}
								}
							}
						}
					}
				}
			}
		}

		if (!defer) {
			Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		}
	}
}


/// <summary>
/// Handles the lighting work that has been put off until later.
/// Each call finishes as many queued cells as the budget allows in queue order,
/// so a sweeping lighting change appears steadily and stays identical on every peer.
/// </summary>
/// <param name="cell_budget">The number of queued cells this routine may finish before yielding.</param>
/// <param name="force">Should the whole queue be finished regardless of the budget?</param>
void LightSourceClass::Process_Lighting(int cell_budget, bool force)
{
	static unsigned _update_frames = 0;
	static unsigned _update_interval = 50;
	static unsigned _last_update_frame = 0;

	_update_frames++;

	// Advance continuous smooth ambient transitions, dynamic lights, and weather states
	if (!force) {
		Update_Lighting_System();
	}

	int remaining = cell_budget;
	bool committed = false;
	for (int i = PendingCells.Count() - 1; i >= 0; i--) {
		if (!force && remaining <= 0) {
			break;
		}
		remaining--;

		PendingCellClass * pending = PendingCells[i];
		CellClass & cell = Map[pending->CellID];
		LightConvertClass * drawer;
		int intensity, ambient, brightness, tile_brightness, alt_brightness;
		cell.Pick_Drawer(drawer, intensity, ambient, brightness, tile_brightness, alt_brightness);
		pending->Converter = drawer;
		pending->Intensity = intensity;
		pending->Ambient = ambient;
		pending->Brightness = brightness;
		pending->TileBrightness = tile_brightness;
		pending->AltBrightness = alt_brightness;

		if (cell.Drawer != pending->Converter ||
			cell.Intensity != (int)pending->Intensity ||
			cell.Ambient != (short)pending->Ambient ||
			cell.Brightness != (short)pending->Brightness ||
			cell.TileBrightness != (short)pending->TileBrightness ||
			cell.AltBrightness != (short)pending->AltBrightness) {
			cell.Init_Drawer(pending->Converter, pending->Intensity, pending->Ambient, pending->Brightness, pending->TileBrightness, pending->AltBrightness);
			committed = true;
		}

		int idx = Cell_Index(pending->CellID);
		if ((unsigned)idx < MAP_CELL_TOTAL) {
			PendingQueued[idx] = 0;
		}
		delete pending;
		PendingCells.Delete_Index(i);
	}

	if (committed) {
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	}

	if (!force && _update_frames > (_last_update_frame + _update_interval)) {
		bool more_to_free = IsometricTileTypeClass::Free_Unused_Drawers(8, false);
		_last_update_frame = _update_frames;
		_update_interval = more_to_free ? 1 : 50;
	}
}


bool LightSourceClass::Has_Negative_Lights(void)
{
	return HasNegativeLights;
}


bool LightSourceClass::Has_Cell_Base_Lights(void)
{
	return HasCellBaseLights;
}


void LightSourceClass::Refresh_Enabled_Lights(void)
{
	Refresh_Enabled_Lights_Internal();
}


/// The terrain whose light shines by night only and is switched on. The list is made anew whenever a light is switched.
DynamicVectorClass<TerrainClass *> const & LightSourceClass::Night_Terrain(void)
{
	return NightTerrain;
}


/// <summary>
/// Adds every enabled light and dynamic point light that reaches this coordinate into the running tint.
/// </summary>
void LightSourceClass::Gather_Cell_Light(Coord const & cell_coord, int & ambient, int & red_tint, int & green_tint, int & blue_tint, bool include_positive)
{
	int const cx = cell_coord.X;
	int const cy = cell_coord.Y;
	int const count = EnabledLights.Count();
	int i = 0;

	__m128 const cxv = _mm_set1_ps((float)cx);
	__m128 const cyv = _mm_set1_ps((float)cy);

	for (; i + 4 <= count; i += 4) {
		EnabledLightRec const * lights = &EnabledLights[i];
		__m128 lx = _mm_set_ps((float)lights[3].X, (float)lights[2].X, (float)lights[1].X, (float)lights[0].X);
		__m128 ly = _mm_set_ps((float)lights[3].Y, (float)lights[2].Y, (float)lights[1].Y, (float)lights[0].Y);
		__m128 vis = _mm_set_ps((float)lights[3].Visibility, (float)lights[2].Visibility, (float)lights[1].Visibility, (float)lights[0].Visibility);
		__m128 dx = _mm_sub_ps(cxv, lx);
		__m128 dy = _mm_sub_ps(cyv, ly);
		__m128 dist_sq = _mm_add_ps(_mm_mul_ps(dx, dx), _mm_mul_ps(dy, dy));
		int mask = _mm_movemask_ps(_mm_cmple_ps(dist_sq, _mm_mul_ps(vis, vis)));
		if (mask == 0) {
			continue;
		}

		alignas(16) float dists[4];
		_mm_store_ps(dists, _mm_sqrt_ps(dist_sq));
		for (int lane = 0; lane < 4; lane++) {
			if ((mask & (1 << lane)) == 0) {
				continue;
			}
			if (!include_positive && lights[lane].IsGpu3DLight && !Is_Negative_Light_Rec(lights[lane])) {
				continue;
			}
			int visibility = lights[lane].Visibility;
			int dist = (int)(dists[lane] + 0.5f);
			if (dist <= visibility) {
				Contribute_Light(lights[lane], dist, ambient, red_tint, green_tint, blue_tint);
			}
		}
	}

	for (; i < count; i++) {
		EnabledLightRec const & light = EnabledLights[i];
		if (!include_positive && light.IsGpu3DLight && !Is_Negative_Light_Rec(light)) {
			continue;
		}
		int dx = cx - light.X;
		int dy = cy - light.Y;
		long long dist_sq = (long long)dx * dx + (long long)dy * dy;
		long long vis_sq = (long long)light.Visibility * light.Visibility;
		if (dist_sq > vis_sq) {
			continue;
		}
		int dist = (int)(std::sqrt((double)dist_sq) + 0.5);
		if (dist <= light.Visibility) {
			Contribute_Light(light, dist, ambient, red_tint, green_tint, blue_tint);
		}
	}

	/*
	 * Dynamic point lights are deliberately left out. Cell lighting is stored on the cell and
	 * only rebuilt now and then, so a two frame flash caught by a relight stayed baked in.
	 * Those lights are drawn as screen glows by the tactical view instead.
	 */
}


/// <summary>
/// Registers a transient dynamic point light source with lifetime and custom falloff.
/// </summary>
void LightSourceClass::Register_Dynamic_Light(Coord const & coord, int visibility, int intensity, int red, int green, int blue, int duration_frames, LightFalloffType falloff, int glow_radius, DynamicLightKind kind)
{
	if (visibility <= 0 || intensity <= 0 || duration_frames <= 0) {
		return;
	}

	/*
	 * Every field is bounded here so the glow pass can never be handed a light large or
	 * long-lived enough to cover the view, whatever a caller or an INI value supplies.
	 */
	visibility = std::min(visibility, CELL_LEPTON * 8);
	intensity = std::min(intensity, 4000);
	duration_frames = std::min(duration_frames, 30);
	if (glow_radius <= 0) {
		glow_radius = (visibility * 3) / 64;
	}

	/*
	 * Keep the list bounded: a long firefight must not grow it without limit. Dropping the
	 * oldest entry only loses a glow that is nearly faded anyway.
	 */
	if (DynamicLights.Count() >= 256) {
		DynamicLights.Delete_Index(0);
	}

	DynamicPointLightRec rec;
	rec.Position = coord;
	rec.Visibility = visibility;
	rec.Intensity = intensity;
	rec.RedTint = std::max(0, red);
	rec.GreenTint = std::max(0, green);
	rec.BlueTint = std::max(0, blue);
	rec.RemainingFrames = duration_frames;
	rec.Falloff = falloff;
	rec.InitialIntensity = intensity;
	rec.TotalFrames = duration_frames;
	rec.GlowRadius = std::clamp(glow_radius, 0, DLIGHT_MAX_GLOW_RADIUS);
	rec.Kind = kind;

	DynamicLights.Add(rec);

	/*
	 * No tactical redraw: dynamic lights never touch cell colours (see Gather_Cell_Light) and
	 * are drawn as glows on the composite in the foreground pass, which runs every frame over
	 * the restored tile cache. Flagging GS_REDRAW_TACTICAL here forced a full 4K terrain
	 * rebuild on every shot fired.
	 */
}


/// <summary>
/// Registers a dynamic explosion light burst.
/// </summary>
void LightSourceClass::Register_Explosion_Light(Coord const & coord, int damage, int r, int g, int b, int duration_frames)
{
	int const clamped_damage = std::clamp(damage, 20, 500);
	int const visibility = CELL_LEPTON * 2 + (clamped_damage * CELL_LEPTON) / 40;
	int const intensity = 1400 + clamped_damage * 3;

	/*
	 * Glow radius grows with the blast but never past DLIGHT_MAX_GLOW_RADIUS (80 px):
	 * Combat_Lighting passes 63..189, which gives roughly 32..72 px.
	 */
	int const glow = std::clamp(12 + (clamped_damage * 32) / 100, 16, DLIGHT_MAX_GLOW_RADIUS);
	Register_Dynamic_Light(coord, visibility, intensity, r, g, b, std::clamp(duration_frames, 2, 6), FALLOFF_INVERSE_SQUARE, glow, DLIGHT_EXPLOSION);
}


/// <summary>
/// Registers small glows at the two ends of a laser beam.
/// </summary>
void LightSourceClass::Register_Laser_Light(Coord const & start, Coord const & end, int r, int g, int b, int duration_frames)
{
	int const frames = std::clamp(duration_frames, 1, 8);

	// The impact end glows a little wider than the emitter end.
	Register_Dynamic_Light(end, CELL_LEPTON, 1600, r, g, b, frames, FALLOFF_INVERSE_SQUARE, 14, DLIGHT_LASER);
	Register_Dynamic_Light(start, (CELL_LEPTON * 3) / 4, 1300, r, g, b, frames, FALLOFF_INVERSE_SQUARE, 10, DLIGHT_LASER);
}


/// <summary>
/// Registers an instantaneous muzzle flash point light.
/// The glow is small and short: visibility*3/64 pixels (infantry ~9, vehicles ~15, heavy
/// vehicles and buildings ~21), held to 8..24 px, gone after at most two ticks.
/// </summary>
void LightSourceClass::Register_Muzzle_Flash(Coord const & coord, int visibility, int r, int g, int b, int duration_frames)
{
	int const glow = std::clamp((visibility * 3) / 64, 8, 24);
	Register_Dynamic_Light(coord, visibility, 1700, r, g, b, std::clamp(duration_frames, 1, 3), FALLOFF_INVERSE_SQUARE, glow, DLIGHT_MUZZLE);
}


/// <summary>
/// Sets the active dynamic weather illumination state.
/// </summary>
void LightSourceClass::Set_Weather_State(WeatherIlluminationType weather)
{
	if (weather != WEATHER_ILLUM_THUNDERSTORM_LIGHTNING && weather != WEATHER_ILLUM_ION_STORM) {
		PreviousWeather = weather;
	}
	if (LightningDecayFrames > 0 && weather != WEATHER_ILLUM_ION_STORM) {
		// Let active lightning flash finish decaying into the newly requested weather state
		return;
	}
	CurrentWeather = weather;
}


/// <summary>
/// Queries the active dynamic weather illumination state.
/// </summary>
WeatherIlluminationType LightSourceClass::Get_Weather_State(void)
{
	return CurrentWeather;
}


/// <summary>
/// Enables or disables dynamic weather ambient modulation on the scenario lighting.
/// Disabled in Purist / Campaign missions without [Weather] so scripted lighting triggers remain untouched.
/// </summary>
void LightSourceClass::Set_Dynamic_Weather_Active(bool active)
{
	DynamicWeatherActive = active;
}


/// <summary>
/// Queries whether dynamic weather ambient modulation is active.
/// </summary>
bool LightSourceClass::Is_Dynamic_Weather_Active(void)
{
	return DynamicWeatherActive;
}


/// <summary>
/// Triggers an instantaneous full-screen thunderstorm lightning flash.
/// </summary>
void LightSourceClass::Trigger_Lightning_Flash(float intensity)
{
	LightningFlash = std::clamp(intensity, 0.60f, 0.90f);
	LightningDecayFrames = 3;
	if (CurrentWeather != WEATHER_ILLUM_ION_STORM && CurrentWeather != WEATHER_ILLUM_THUNDERSTORM_LIGHTNING) {
		PreviousWeather = CurrentWeather;
		CurrentWeather = WEATHER_ILLUM_THUNDERSTORM_LIGHTNING;
	}
	if (Scen != NULL) {
		float const base_amb = static_cast<float>(
			IonStormClass::Is_Ion_Storm_Active() ? Scen->IonAmbientLight : Scen->AmbientLight
		);
		SmoothAmbient = std::max(SmoothAmbient, base_amb * (0.85f + LightningFlash * 0.65f));
	}

	/*
	 * Render-only: the visible flash is a screen brighten drawn by IonStormClass::Weather_Render
	 * over the restored tile cache. Cells are never relit and no tactical redraw is flagged.
	 */
}


/// <summary>
/// Advances smooth continuous ambient transitions, dynamic light lifespans, and weather lighting.
/// </summary>
void LightSourceClass::Update_Lighting_System(void)
{
	if (LastLightingUpdateFrame == Frame) {
		return;
	}
	LastLightingUpdateFrame = Frame;
	LightingFrames++;

	if (Scen != NULL && !ScenarioInit && !Scen->IsReadingScenario && !ScenarioBaselineCaptured) {
		ScenarioBaseRedTint = std::max(1, Scen->RedTint);
		ScenarioBaseGreenTint = std::max(1, Scen->GreenTint);
		ScenarioBaseBlueTint = std::max(1, Scen->BlueTint);
		SmoothAmbient = static_cast<float>(Scen->CurrentAmbientLight);
		TargetAmbient = SmoothAmbient;
		SmoothRedTint = static_cast<float>(ScenarioBaseRedTint) / 100.0f;
		SmoothGreenTint = static_cast<float>(ScenarioBaseGreenTint) / 100.0f;
		SmoothBlueTint = static_cast<float>(ScenarioBaseBlueTint) / 100.0f;
		TargetRedTint = SmoothRedTint;
		TargetGreenTint = SmoothGreenTint;
		TargetBlueTint = SmoothBlueTint;
		ScenarioBaselineCaptured = true;
	}

	// Smoothly decay lightning flash over 3 frames back to the underlying weather state
	if (LightningDecayFrames > 0) {
		--LightningDecayFrames;
		if (LightningDecayFrames == 0) {
			LightningFlash = 0.0f;
			if (CurrentWeather == WEATHER_ILLUM_THUNDERSTORM_LIGHTNING) {
				CurrentWeather = PreviousWeather;
			}
		} else {
			LightningFlash *= 0.50f;
		}
	}

	// Synchronize with active scenario and ion storm
	bool const ion_active = IonStormClass::Is_Ion_Storm_Active();
	if (ion_active) {
		CurrentWeather = WEATHER_ILLUM_ION_STORM;
	} else if (CurrentWeather == WEATHER_ILLUM_ION_STORM) {
		CurrentWeather = PreviousWeather;
	}

	if (Scen != NULL && !ScenarioInit && !Scen->IsReadingScenario) {
		if (ion_active) {
			float const ion_base = static_cast<float>(Scen->IonAmbientLight);
			float mod_r = 1.0f, mod_g = 1.0f, mod_b = 1.0f;
			Calculate_Weather_Illumination(
				static_cast<int>(WEATHER_ILLUM_ION_STORM),
				ion_base,
				TargetAmbient,
				mod_r,
				mod_g,
				mod_b,
				LightingFrames,
				LightningFlash
			);
			TargetRedTint = mod_r * (static_cast<float>(std::max(1, Scen->IonRedTint)) / 100.0f);
			TargetGreenTint = mod_g * (static_cast<float>(std::max(1, Scen->IonGreenTint)) / 100.0f);
			TargetBlueTint = mod_b * (static_cast<float>(std::max(1, Scen->IonBlueTint)) / 100.0f);

			float const blend_rate = (LightningFlash > 0.05f) ? 0.80f : 0.18f;
			SmoothAmbient += (TargetAmbient - SmoothAmbient) * blend_rate;
			SmoothRedTint += (TargetRedTint - SmoothRedTint) * blend_rate;
			SmoothGreenTint += (TargetGreenTint - SmoothGreenTint) * blend_rate;
			SmoothBlueTint += (TargetBlueTint - SmoothBlueTint) * blend_rate;
		} else if (LightningDecayFrames > 0 || CurrentWeather != WEATHER_ILLUM_CLEAR) {
			/*
			 * Render-side smoothed values only. The scenario ambient itself (which the cells are
			 * lit from) is owned by the weather director in IonStormClass::Weather_AI, which
			 * already folds weather and the day-night cycle into Scen->CurrentAmbientLight and
			 * the scenario tint, so it is used here as the base and never written.
			 */
			float const base_ambient = static_cast<float>(Scen->CurrentAmbientLight);
			float weather_ambient = base_ambient;
			float mod_r = 1.0f, mod_g = 1.0f, mod_b = 1.0f;
			Calculate_Weather_Illumination(
				static_cast<int>(CurrentWeather),
				base_ambient,
				weather_ambient,
				mod_r,
				mod_g,
				mod_b,
				LightingFrames,
				LightningFlash
			);
			TargetAmbient = base_ambient * (1.0f + LightningFlash * 0.75f);
			TargetRedTint = mod_r * (static_cast<float>(std::max(1, Scen->RedTint)) / 100.0f);
			TargetGreenTint = mod_g * (static_cast<float>(std::max(1, Scen->GreenTint)) / 100.0f);
			TargetBlueTint = mod_b * (static_cast<float>(std::max(1, Scen->BlueTint)) / 100.0f);

			float const blend_rate = (LightningFlash > 0.05f) ? 0.80f : 0.08f;
			SmoothAmbient += (TargetAmbient - SmoothAmbient) * blend_rate;
			SmoothRedTint += (TargetRedTint - SmoothRedTint) * blend_rate;
			SmoothGreenTint += (TargetGreenTint - SmoothGreenTint) * blend_rate;
			SmoothBlueTint += (TargetBlueTint - SmoothBlueTint) * blend_rate;
		} else {
			// Campaign / Purist baseline: faithfully track scenario lighting and triggers
			TargetAmbient = static_cast<float>(Scen->CurrentAmbientLight);
			TargetRedTint = static_cast<float>(Scen->RedTint) / 100.0f;
			TargetGreenTint = static_cast<float>(Scen->GreenTint) / 100.0f;
			TargetBlueTint = static_cast<float>(Scen->BlueTint) / 100.0f;

			SmoothAmbient += (TargetAmbient - SmoothAmbient) * 0.20f;
			SmoothRedTint += (TargetRedTint - SmoothRedTint) * 0.20f;
			SmoothGreenTint += (TargetGreenTint - SmoothGreenTint) * 0.20f;
			SmoothBlueTint += (TargetBlueTint - SmoothBlueTint) * 0.20f;
		}
	}

	// Age out and smoothly attenuate dynamic point lights. They are render-only glows redrawn
	// every frame in the foreground pass, so ageing them needs no tactical redraw.
	for (int i = DynamicLights.Count() - 1; i >= 0; --i) {
		DynamicPointLightRec & dlight = DynamicLights[i];
		dlight.RemainingFrames--;
		if (dlight.RemainingFrames <= 0) {
			DynamicLights.Delete_Index(i);
		} else if (dlight.TotalFrames > 1) {
			float const life_t = std::clamp(
				static_cast<float>(dlight.RemainingFrames) / static_cast<float>(dlight.TotalFrames),
				0.0f,
				1.0f
			);
			float const smooth_fade = life_t * (2.0f - life_t);
			dlight.Intensity = std::max(1, static_cast<int>(static_cast<float>(dlight.InitialIntensity) * smooth_fade + 0.5f));
		}
	}
}


/// <summary>
/// Fetches the list of active dynamic point lights.
/// </summary>
DynamicVectorClass<DynamicPointLightRec> const & LightSourceClass::Get_Dynamic_Lights(void)
{
	return DynamicLights;
}


/// <summary>
/// Clears all active dynamic point lights.
/// </summary>
void LightSourceClass::Clear_Dynamic_Lights(void)
{
	DynamicLights.Clear();
}


/// <summary>
/// Fetches the smooth continuous ambient light level.
/// </summary>
float LightSourceClass::Get_Smooth_Ambient(void)
{
	return SmoothAmbient;
}


/// <summary>
/// Fetches the smooth continuous RGB color temperature tint.
/// </summary>
void LightSourceClass::Get_Smooth_Tint(float & r, float & g, float & b)
{
	r = SmoothRedTint;
	g = SmoothGreenTint;
	b = SmoothBlueTint;
}


/// <summary>
/// Submits this light source to the game state checksum.
/// This routine is used by the network sync check so that every machine can prove it
/// agrees about the lighting in the scene.
/// </summary>
/// <param name="crc">The checksum engine to feed this object's state into.</param>
void LightSourceClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Intensity);
	crc(RedTint);
	crc(GreenTint);
	crc(BlueTint);
	crc(Visibility);
	crc(IsEnabled);
	crc((int)Falloff);
}


/// <summary>
/// Fetches the class identifier this object is persisted under.
/// </summary>
/// <param name="retval">Destination for the class identifier.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE LightSourceClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_LightSource;
	return(S_OK);
}


/// <summary>
/// Lists the members this light source carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void LightSourceClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Intensity);
	stream.Serialize(RedTint);
	stream.Serialize(GreenTint);
	stream.Serialize(BlueTint);
	stream.Serialize(Position);
	stream.Serialize(Visibility);
	stream.Serialize(IsEnabled);
	stream.Serialize((int&)Falloff);
	// PendingCells -- the relighting queue and its gate, shared by every light.
	// Recalc
}


/// <summary>
/// Fetches the RTTI type identifier of this object.
/// </summary>
/// <returns>Returns with RTTI_LIGHTSOURCE.</returns>
RTTIType LightSourceClass::Fetch_RTTI(void) const
{
	return(RTTI_LIGHTSOURCE);
}
