/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "abstract.h"


class LightConvertClass;
class TerrainClass;
template<class T> class DynamicVectorClass;


/*
 * Attenuation curves for light sources.
 */
enum LightFalloffType {
	FALLOFF_LINEAR = 0,
	FALLOFF_SMOOTHSTEP = 1,
	FALLOFF_INVERSE_SQUARE = 2
};

/*
 * Dynamic weather illumination states.
 */
enum WeatherIlluminationType {
	WEATHER_ILLUM_CLEAR = 0,
	WEATHER_ILLUM_OVERCAST = 1,
	WEATHER_ILLUM_RAIN = 2,
	WEATHER_ILLUM_THUNDERSTORM_LIGHTNING = 3,
	WEATHER_ILLUM_ION_STORM = 4,
	WEATHER_ILLUM_NIGHT_DUSK = 5,
	WEATHER_ILLUM_SNOW = 6,
	WEATHER_ILLUM_TIBERIUM_SPORE = 7,
	WEATHER_ILLUM_DUST_STORM = 8,
	WEATHER_ILLUM_BLIZZARD = 9
};

/*
 * What raised a transient dynamic light. The tactical glow pass picks the glow strength from it.
 */
enum DynamicLightKind {
	DLIGHT_GENERIC = 0,
	DLIGHT_MUZZLE = 1,
	DLIGHT_EXPLOSION = 2,
	DLIGHT_LASER = 3
};

/*
 * Upper bound, in screen pixels, of the horizontal radius of any transient light glow.
 */
static const int DLIGHT_MAX_GLOW_RADIUS = 80;

/*
 * Transient dynamic point light record for weapons, explosions, and flashes.
 * Render-only: nothing here is saved, checksummed or read by the simulation.
 */
struct DynamicPointLightRec
{
	Coord Position;
	int Visibility;
	int Intensity;
	int RedTint;
	int GreenTint;
	int BlueTint;
	int RemainingFrames;
	LightFalloffType Falloff;
	int InitialIntensity;
	int TotalFrames;
	int GlowRadius;			// Horizontal glow radius in screen pixels (0..DLIGHT_MAX_GLOW_RADIUS).
	DynamicLightKind Kind;
};


class LightSourceClass : public AbstractClass
{
		typedef AbstractClass BASECLASS;

	public:
		LightSourceClass(Coord coord, int visibility, int intensity, int red, int green, int blue, LightFalloffType falloff = FALLOFF_INVERSE_SQUARE);
		LightSourceClass(void);
		virtual ~LightSourceClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		static void Reset(void);
		static void Relight_Map(void);
		static void Process_Lighting(int cell_budget, bool force = false);
		static void Gather_Cell_Light(Coord const & cell_coord, int & ambient, int & red_tint, int & green_tint, int & blue_tint, bool include_positive = true);
		static bool Has_Negative_Lights(void);
		static bool Has_Cell_Base_Lights(void);
		static void Refresh_Enabled_Lights(void);
		static DynamicVectorClass<TerrainClass *> const & Night_Terrain(void);

		// Dynamic lighting and weather orchestration
		static void Register_Dynamic_Light(Coord const & coord, int visibility, int intensity, int red, int green, int blue, int duration_frames = 1, LightFalloffType falloff = FALLOFF_INVERSE_SQUARE, int glow_radius = 0, DynamicLightKind kind = DLIGHT_GENERIC);
		static void Register_Explosion_Light(Coord const & coord, int damage, int r = 1200, int g = 900, int b = 400, int duration_frames = 4);
		static void Register_Laser_Light(Coord const & start, Coord const & end, int r, int g, int b, int duration_frames = 2);
		static void Register_Muzzle_Flash(Coord const & coord, int visibility = 384, int r = 1400, int g = 1100, int b = 600, int duration_frames = 2);
		static void Set_Weather_State(WeatherIlluminationType weather);
		static WeatherIlluminationType Get_Weather_State(void);
		static void Set_Dynamic_Weather_Active(bool active);
		static bool Is_Dynamic_Weather_Active(void);
		static void Trigger_Lightning_Flash(float intensity = 0.75f);
		static void Update_Lighting_System(void);
		static DynamicVectorClass<DynamicPointLightRec> const & Get_Dynamic_Lights(void);
		static void Clear_Dynamic_Lights(void);
		static float Get_Smooth_Ambient(void);
		static void Get_Smooth_Tint(float & r, float & g, float & b);

		virtual RTTIType Fetch_RTTI(void) const override;
		virtual void Compute_CRC(CRCEngine &) const override;

		bool Is_Enabled(void) const {return(IsEnabled);};
		void Enable(bool defer = false);
		void Disable(bool defer = false);
		void Recalculate_Affected_Cells(bool defer = false);

	public:
		class PendingCellClass
		{
			public:
				PendingCellClass(Cell cell) :
					Converter(NULL),
					Intensity(0x10000),
					Ambient(0),
					Brightness(1000),
					TileBrightness(1000),
					AltBrightness(1000),
					CellID(cell)
				{
				}

			public:
				/*
				 * This is the drawer last picked for the cell. Process_Lighting picks
				 * again at commit so a light that has since gone out is not written back.
				 */
				LightConvertClass * Converter;

				/*
				 * These are the lighting values picked along with the drawer, held here
		 * until this cell is committed to the map. They are the cell members of
		 * the same names.
				 */
				unsigned int Intensity;
				unsigned short Ambient;
				unsigned short Brightness;
				unsigned short TileBrightness;
				unsigned short AltBrightness;

				/*
				 * This is the cell that is waiting to be relit.
				 */
				Cell CellID;
		};

	public:
		/*
		 * This is the brightness of this light at its center, as a fixed point value scaled
		 * by 1000. What a cell actually receives falls off linearly with distance out to the
		 * Visibility radius.
		 */
		int Intensity;

		/*
		 * These are the color tints this light adds to the cells it reaches, each a fixed
		 * point value scaled by 1000 and each falling off with distance as the Intensity
		 * does, so that a light may glow in a color of its own.
		 */
		int RedTint;
		int GreenTint;
		int BlueTint;

		/*
		 * This is the point the light shines from, fixed when the source is created.
		 */
		Coord Position;

		/*
		 * This is the radius, expressed in leptons, that this light reaches. Cells further
		 * out than this are left alone.
		 */
		int Visibility;

		/*
		 * Radial attenuation profile (linear, smoothstep, or inverse-square).
		 */
		LightFalloffType Falloff;

		/*
		 * Render-only marker (transient, never serialized/CRC'd): true while this light's
		 * radial illumination is replaced by a GPU 3D post/dome light (GALITE, GATECH).
		 */
		bool IsGpu3DLight;

		/*
		 * Render-only marker (transient, set while the lights are listed): true for a light of the terrain that shines by
		 * night only (terrainlight.h).
		 */
		bool IsNightLight;

	private:
		/*
		 * If this light is switched on and contributing to the cells around it, then this
		 * flag will be true. A light is created switched off so that its owner can settle it
		 * into place before the map is relit around it.
		 */
		bool IsEnabled;

		/*
		 * This is the queue of cells whose relighting has been put off until later. Entries
		 * pile up as lights are switched on and off and are drained by Process_Lighting,
		 * which finishes a fixed number of cells each logic tick so that a sweeping
		 * lighting change cannot stall the game.
		 */
		static DynamicVectorClass<PendingCellClass *> PendingCells;

		/*
		 * Active dynamic lights (muzzle flashes, explosions, laser glows).
		 */
		static DynamicVectorClass<DynamicPointLightRec> DynamicLights;

		/*
		 * Smooth continuous ambient and color temperature state.
		 */
		static WeatherIlluminationType CurrentWeather;
		static WeatherIlluminationType PreviousWeather;
		static float SmoothAmbient;
		static float TargetAmbient;
		static float SmoothRedTint;
		static float SmoothGreenTint;
		static float SmoothBlueTint;
		static float TargetRedTint;
		static float TargetGreenTint;
		static float TargetBlueTint;
		static float LightningFlash;
		static int LightningDecayFrames;
		static unsigned long LightingFrames;
		static int LastLightingUpdateFrame;
		static bool ScenarioBaselineCaptured;
		static int ScenarioBaseRedTint;
		static int ScenarioBaseGreenTint;
		static int ScenarioBaseBlueTint;
		static bool DynamicWeatherActive;

	public:
		/*
		 * If a light source changing state should relight the cells around it, then this
		 * flag will be true. It is cleared while lights are being created or destroyed in
		 * bulk, so that the map is not rebuilt once for every light involved.
		 */
		static bool Recalc;
};

extern DynamicVectorClass<LightSourceClass *> LightSources;
