/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "keepstate.h"

#include "theme.hh"

#include <unknwn.h>

class SaveStreamClass;
class ShapeSet;
class SpecialClass;
class Surface;
#include "_rect.h"
class CCINIClass;
namespace WeatherWord { struct Readout; }

/*
 * Dynamic Atmospheric Weather Types
 */
enum WeatherType {
	WEATHER_NONE = 0,
	WEATHER_RAIN,
	WEATHER_SNOW,
	WEATHER_TIBERIUM_SPORE,
	WEATHER_ION_STORM,
	WEATHER_DUST_STORM,
	WEATHER_BLIZZARD		// The dust storm's winter form (snow theater): wind-driven snow, white-out, cut sight.
};

/*
 * The look of the hour and the weather for the GPU world view (modernization/docs/gpu_lighting.md
 * section 20). Render-only: read from the director's derived state and Frame, never written back.
 */
struct DaylightLookType
{
	bool Hourly = false;			// The hour table lights the map (Definitive day-night clock); otherwise noon values.
	float Hour = 12.0f;				// 0 .. 24.
	float Moon = 0.0f;				// 0 day .. 1 night.
	float MoonLight = 1.0f;			// Lit share of the moon tonight, 0 new .. 1 full (lunar cycle); 1 when no cycle runs.
	float Sun[3] = {1.03f, 1.00f, 0.96f};	// Sun or moon colour, luma 1.
	float SunStrength = 1.0f;		// Hour times weather, 0 .. 1.
	float ShadowDark = 0.5f;		// Share of the light a painted shadow removes (stock 0.5).
	float ShadowStretch = 1.0f;		// Painted shadow length along its own direction, 1 .. 1.3.
	float SkyRel[3] = {1.0f, 1.0f, 1.0f};	// Shadow-side colour over noon's, luma 1.
	float SunRel[3] = {1.0f, 1.0f, 1.0f};	// Highlight colour over noon's, luma 1.
	float Desaturate = 0.0f;		// Share of colour the weather takes, 0 .. 0.35.
	float Fog = 0.0f;				// Fog veil, 0 .. 0.3.
	float FogRgb[3] = {0.74f, 0.76f, 0.78f};
	float Heat = 0.0f;				// Midday heat over sand, 0 .. 1.
	float Ion = 0.0f;				// Ion storm, 0 .. 1.
	float LowSun = 0.0f;			// How low the sun stands by the hour alone, 0 (09:00 to 15:00, night, and without the hour table) .. 1 (06:00, 18:00).
	int MoonPhase = 4;				// Tonight's phase (lunar.h); full when no cycle runs.
	float Cover = 0.0f;				// How much of the sun or moon the weather hides, 0 clear .. 1 heavy cloud, rain, snow, dust, fog or ion storm.
	float Grade = 0.0f;				// Share of the environment's own light colour (atmosphere.h) in SkyRel and SunRel, 0 .. 1.
	float MoonLift[3] = {0.0f, 0.0f, 0.0f};	// The environment's moonlight (atmosphere.h MoonLift) now.
};

/*
 * The two storm looks (modernization/docs/weather_audit.md, "Two storm looks"). Every storm colour the
 * render path draws comes from one palette, blended between the kinds by
 * IonStormClass::Render_Tiberium_Charge, so the looks cannot drift apart. Render-only.
 */
enum StormKindType {
	STORM_KIND_ORDINARY = 0,	// Thunderstorms and bolts outside an ion storm: blue-white lightning and flashes.
	STORM_KIND_TIBERIUM,		// Any ion storm: Tiberium-charged, green-sheathed lightning, green-teal sky.
	STORM_KIND_OLIVE,			// The ion storm of a theater whose own is yellow-olive (stormlight.h); stands in for STORM_KIND_TIBERIUM there.
	STORM_KIND_COUNT
};

struct StormPaletteType
{
	float Bolt[3];			// Lightning glow around its white core (0..1).
	float BoltAfter[3];		// The glow it fades into.
	bool IsBoltGreen;		// Does a charged bolt show the green of the effects shader (fs_cfx.sc)? Else its own colours above.
	float StrikeLight[3];	// Light a strike throws on ground, buildings and units.
	float StrikeCore[3];	// The glow where a bolt meets the ground, ...
	float StrikeDome[3];	// ... the wide faint one round it ...
	float StrikeRing[3];	// ... and the ring that runs outward.
	float Flash[3];			// GPU screen flash gain per channel.
	float CpuFlash[3];		// Classic view flash target per channel, share of full white.
	float Cloud[3];			// Storm cloud layer: the colour it darkens toward.
	float CloudGlow[3];		// Light in the cloud around a strike, and the colour of its veins.
	float Veins;			// Luminous vein strength in the cloud at a full storm (0 none).
	float Sheen[3];			// Radiance on metal.
	float RainShift[3];		// Drop colour shift at a full ion storm, 0..255 units.
	float DustStreak[3];	// Dust rain streak colour, 0..255.
	float DustMote[3];		// Dust rain grain colour, 0..255.
	float TiberiumAnswer;	// Tiberium near a strike glows with this share of the strike light (0 none).
	float Grade[3];			// World colour grade at a full storm, per channel (1 none).
};

class IonStormClass
{
	public:
		static void Init(void);
		static HRESULT Save(IStream * stream);
		static HRESULT Load(IStream * stream);

		static void Serialize(SaveStreamClass & stream);

		static void Do_Screen_Static(int shapenum);
		static void Lightning_Bolt(Cell cell);
		static void Set_Ion_Storm_Active(bool active);
		static bool Is_Ion_Storm_Active(void);
		static void Ion_Storm_Begin(int duration, int warning=0);
		static void Ion_Storm_End(void);
		static void AI(void);
		static void Apply_Secondary_Effect(bool do_static);

		/*
		 * Dynamic Atmospheric Weather System
		 */
		static void Weather_Init(void);
		static void Weather_AI(bool held = false);
		static void Weather_Show(void);							// The weather and the light of this frame while no tick runs (the map editor).
		static void Weather_Render(Surface & surface, Rect const & tactical_rect);
		static void Weather_Set_Spore_Sources(Coord const * sources, uint8_t const * species, int count, int tiberium_cells, unsigned int time_ms, int total_view_cells = -1);
		static void Set_Weather(WeatherType type, int intensity = 50);
		static WeatherType Get_Weather(void);
		static void Trigger_Lightning_Flash(void);
		static void Weather_Read_Scenario_INI(CCINIClass const & ini);
		static void Weather_Post_Load(void);
		static bool Weather_Config_Write(IStream * stream);
		static bool Weather_Config_Read(IStream * stream);
		static void Weather_Flash(int strength);
		static bool Weather_Is_Active(void);
		static int Weather_Flash_Serial(void) { return(FlashSerial); }	// Read-only (ambient sound): changes with every lightning flash.
		static bool Weather_Flash_Is_Close(void);						// Read-only (audio): last flash struck near the view.
		static int Weather_Precip_Level(void) { return(PrecipLevel); }	// Read-only (ambient sound): precipitation 0..1024.
		static int Weather_Ion_Level(void);						// Read-only (radio and picture interference): ion storm 0..1024; 0 in a Definitive regular storm.
		static int Weather_Storm_Level(void);					// Read-only (radio and picture interference): Definitive regular storm 0..1024; 0 otherwise.
		static int Sim_Ion_Warning_Frames(void);				// Sim: countdown frames remaining before scheduled ion storm breaks (0 if none/active).
		static constexpr float STORM_INTERFERENCE = 0.33f;		// A regular storm's interference as a share of an ion storm's.
		static void Weather_Lobby_Ion_Storms(SpecialClass & special, CCINIClass const & ini);	// Sim: the lobby's "Ion storms" into the match's special flags as the scenario is read.
		static int Weather_Daylight(void);
		static void Weather_Script_Lighting(int ambient);		// Sim: a mission trigger set the ambient light.
		static int Sim_Darkness(void);							// Sim: 0 day .. 1024 night, pure function of Frame.
		static int Sim_Night_Penalty(void);						// Sim: Sim_Darkness scaled by tonight's moon (0 .. 1280, light model 3), for the night accuracy penalty.
		static bool Sim_Day_Phase(int & day_u, bool & running);	// Sim: day phase 0..65535 ignoring _BenchDayU; false without day-night clock.
		static int Sim_Hour_Minutes(void);						// Sim: time of day 0..1439 ignoring _BenchDayU (720 without clock).
		static int Sim_Cloud_Level(void);						// Sim: cloud cover 0..1024, pure integer function of Frame and weather config.
		static int Sim_Morning_Fog_Level(void);					// Sim: deterministic fog veil 0..1024, pure integer ignoring _BenchDayU.
		static int Sim_Weather_System_Type(void);				// Sim: active weather system kind (0=clear..6=storm), pure integer.
		static int Sim_Dust_Level(void);						// Sim: dust storm 0..1024, pure function of Frame, weather seed and [Weather].
		static int Sim_Blizzard_Level(void);					// Sim: blizzard 0..1024 on snow theaters (0 otherwise).
		static int Sim_Sight_Range(int sight);					// Sim: sight range in cells after the dust storm reduction.
		static int Sim_Rain_Level(void);						// Sim: falling rain 0..1024 (0 on snow maps), pure function of Frame, weather seed and [Weather].
		static int Sim_Wind_Speed(void);						// Sim: wind speed 0..1024, pure integer function of Frame and weather state.
		static int Sim_Wetness(void);							// Sim: surface wetness 0..1024 (0 on snow maps).
		static int Sim_Snow_Cover(void);						// Sim: accumulated snow cover 0..1024 on snow maps (0 otherwise).

		// How wet and how snowed over the ground is, and how much of the wet the picture shows yet. A load works the first two
		// out anew in coarser steps, and starts the last from dry ground (keepstate.h).
		static std::function<void()> Keep_Sim_Ground(void);

		static int Render_Night_Level(void);					// Render-only: 0 day .. 1024 night.
		static int Night_Lamp_Level(void);						// How much of their light lamps that shine by night only give, 0 by day .. 1024.
		static float Render_Storm_Darkness(void);				// Render-only: 0 clear .. 1 ion storm, heavy rain/snow or dust storm (drives headlights).
		static float Render_Cloud_Shadow(void);				// Render-only: GPU cloud shadow strength 0 .. 0.22.
		static float Render_Fair_Cloud_Shadow(void);			// Render-only: fair-weather cloud patches 0 .. 0.11 (clear sky).
		static float Render_Fair_Cloud_Tile_Scale(void);		// Render-only: their texture repeat, times the overcast layer's.
		static void Render_Fair_Cloud_Cover(float & core, float & edge);	// Render-only: ground share under patch cores / edges.
		static float Render_Cloud_Cover(void);					// Render-only: the director's cloud cover 0..1 (the sky cloud layer gives way to it).
		static bool Render_Atmosphere_On(void);					// Render-only: off only in a bench run (Bench_Set_Atmosphere).
		static bool Render_Is_Mutated(void);					// Render-only: the map wears the Mutated look (atmosphere.h ENV_MUTATED).
		static void Render_Surface_State(float & wet, float & rain, float & snow, float & dust);	// Render-only: surfaces' wetness, falling rain, snow dusting, dust film 0..1.
		static float Render_Dust_Level(void);					// Render-only: GPU dust storm haze 0 .. 1.
		static float Render_Blizzard_Level(void);				// Render-only: active blizzard strength 0 .. 1 (0 on calm snow maps).
		static bool Render_Is_Blizzard(void);					// Render-only: the storm channel draws as a blizzard (snow theater).
		static int Sim_Wind_Direction();	// Nearest map facing the wind blows toward.
		static void Render_Wind(float & east, float & north);
		static void Render_Base_Wind(float & east, float & north);	// Match-constant wind axis for spatial shader projections.
		static int Sim_Env(void);								// Sim: environment (atmosphere.h Atmosphere::Env) from deterministic map/scenario state.
		static int Sim_Crowds_Mode(void);						// Sim: [Weather] / [Basic] Crowds override (CrowdMath::ModeOverride).
		static bool Sim_Ion_Approaching(void);					// Sim: true during an ion storm, warning countdown, ion ramp, or within 45 s before a scheduled WSYS_ION.
		static int Render_Env(void);							// Render-only: the environment (atmosphere.h Atmosphere::Env).
		static int Render_Birds_Mode(void);						// Render-only: [Weather] Birds override (BirdMath::Mode).
		static int Render_Crowds_Mode(void);					// Render-only: [Weather] / [Basic] Crowds override (CrowdMath::ModeOverride).
		static bool Render_Ion_Approaching(void);				// Render-only: true during an ion storm, warning countdown, ion ramp, or within 45 s before a scheduled WSYS_ION.
		static float Render_Wind_Storm(void);					// Render-only: light wind storm 0..1 with its gusts (a pure function of Frame, weather seed and [Weather] WindStorms); 0 most of the time.
		static void Bench_Set_Atmosphere(char const * env, char const * kind, int level, int hour, int mode);	// Bench only (viewdiag.cpp): force environment, pinned event, level 0..100, hour and atmosphere mode.
		static void Bench_Set_Moon(int phase);							// Bench only (viewdiag.cpp): force tonight's moon phase (lunar.h).
		static void Bench_Hold_Hour(float hour);						// Bench only (previewfilm.cpp): hold the day clock at this hour, below zero lets it run.
		static void Bench_Force_Flash(int frame);						// Bench only (viewdiag.cpp): start the pinned event's sky flash at this game frame.
		static void Bench_Harmless_Bolt(Cell cell, unsigned seed);		// Bench only (viewdiag.cpp): fire a render-only harmless lightning strike at cell.
		static void Render_Atmosphere_Sea(float & wind, float & rain, float & dust);	// Render-only: the environment atmosphere's wind, drizzle and dust as sea state inputs 0..1 (atmosphere.h).
		static void Render_Atmo_Weather(float & rain, float & snow, float & dust, float & wind, bool & blizzard);	// Render-only: atmosphere event contributions for audio/foliage/surfaces.
		static void Render_Atmo_Event(int & kind, float & level);						// Read-only (ambient audio): active Atmosphere::Kind and eased level 0..1.
		static bool Render_Dust_Devil_Coord(Coord & coord);								// Read-only (ambient audio): active dust devil world position.
		static float Render_Wind_Storm_Peak(void);				// Render-only: the same without the gusts (the spell's swell); particle counts follow it.
		static int Night_Object_Brightness(int brightness);		// Render-only object brightness floor.
		static float Render_Night_Headroom(bool object);		// Daylight colour over the colour drawn now (1 by day); object: with the floor above.
		static void Render_Night_Tint(float rgb[3]);			// Render-only: per channel, daylight tint over the tint drawn now.
		static void Render_Bright_Tint(float rgb[3]);			// Render-only: per channel, what the finished picture makes of a bright light in the environment's colours of this hour.
		static bool Ion_Tint_In_Drawers(void);					// Render-only: storm tint is baked into the drawers (CPU path), not a GPU grade.
		static void Render_Daylight_Look(DaylightLookType & look);	// Render-only: this frame's hour and weather look.
		static bool Clock_Phase(int & phase, bool & running);	// Read-only (HUD clock): the day phase 0..65535; false when the map has no time of day.
		static bool Moon_Phase(int & phase);					// Read-only (HUD clock): tonight's moon phase (lunar.h); false without a running day and night cycle.
		static bool Weather_Readout(WeatherWord::Readout & out, bool forecast = true);	// Read-only (HUD clock): the weather word now and, with forecast, the next known change; false without a scenario.
		static float Render_Interference(void);					// Render-only: interference burst 0..1 (the picture), lighter in a regular storm.
		static float Render_Ion_Storm(void);					// Render-only: ion storm look 0..1 times the Developer page's ion storm slider (0..2).
		static bool Render_Ion_Calm(void);						// Render-only: Reduce flashes asks for no flicker, arcs or flash-lit cloud.
		static float Render_Lightning_Flash(void);				// Render-only: the lightning flash envelope 0..1 of the last drawn frame, any storm; 0 with Reduce flashes.
		static bool Render_Ion_Strike(unsigned & serial, unsigned & since_ms, float & x, float & y);	// Render-only: the latest bolt of an ion storm for charged objects: its number, its age on the render clock and its place in view pixels; false without one in the last 1.5 s or with Reduce flashes.
		static StormPaletteType const & Storm_Palette(StormKindType kind);	// The fixed palette of one storm kind; STORM_KIND_TIBERIUM gives the map's own kind of ion storm.
		static float Render_Tiberium_Charge(void);				// Render-only: storm kind 0 ordinary .. 1 Tiberium-charged (any ion storm), eased over seconds of game time.
		static float Render_Tiberium_Reach(void);				// Render-only: how far the light of Tiberium reaches on the ground, as a share of its usual reach (atmosphere.h TiberiumLess).
		static int Render_Noon_Ambient(void);					// Render-only: the ambient, percent, of a clear noon on this map, never below the one every map without a colour has at noon.
		static float Render_Tiberium_Share(bool added);			// Render-only: Tiberium's brightness in an ion storm as a share of its storm-free brightness, 1 without a storm. added: for its haze and light, which are drawn after the storm's dim and so take that too.
		static void Render_Ground_Film(float & dew, float & dust);	// Render-only: dew and dust of the atmosphere options on open ground now, 0..1 (Temperate dawn, Desert day).
		static float Render_Storm_Cast(float green[3], float amber[3]);	// Render-only: the ion storm's colour on the scene: its share now (0 without a storm) and the two colours it drifts between, each a multiply per channel at full share and at luma 1.
		static bool Render_Is_Storm_Split(void);					// Render-only: is the storm of this map its theatre's own, which parts the picture into lit and shaded tones (stormlight.h SplitLook)?
		static void Render_Storm_Palette(StormPaletteType & palette);	// Render-only: the two palettes blended by Render_Tiberium_Charge.

	private:
		/*
		 * If an ion storm is raging over the battlefield, then this flag will be true.
		 * While it is set, ion sensitive locomotors have no power and the world wears
		 * the ion tint.
		 */
		static bool IsActive;

		/*
		 * This is the game frame that the current storm broke on. Together with the
		 * duration it decides when the storm has blown itself out.
		 */
		static int StartFrame;

		/*
		 * This is how long the storm is to last, expressed in game frames. A storm that
		 * is still waiting to break carries its duration here as well, so that the
		 * deferment can hand it over when the wait is up. If -1, the storm never expires.
		 */
		static int Duration;

		/*
		 * This is the number of game frames still to wait before a scheduled storm
		 * breaks, counted down once per frame. The player is warned every fifteen seconds
		 * as it runs out. Zero means that no storm is pending.
		 */
		static int Deferment;

		/*
		 * This points to the screen static shapes that are tiled over the tactical view
		 * while the palettes are being tinted. They are fetched the first time they are
		 * needed and kept for the rest of the session.
		 */
		static ShapeSet const * StaticShape;

		/*
		 * This is the music that was playing when the storm rolled in, remembered so that
		 * it can be resumed once the storm passes. Between storms it holds
		 * THEME_PICK_ANOTHER.
		 */
		static ThemeType PreviousTheme;

		/*
		 * Global weather director state. Everything here is either derived purely from
		 * Frame and the weather seed every logic tick, or is render-only, so none of it
		 * needs to be saved. See the notes in ion.cpp.
		 */
		static WeatherType CurrentWeather;	// What the render path draws (derived each tick).
		static int WeatherIntensity;		// Precipitation 0..100 (derived each tick).
		static int CloudLevel;				// Cloud cover 0..1024 (derived each tick).
		static int PrecipLevel;				// Precipitation 0..1024 (derived each tick).
		static int IonLevel;				// Ion storm look 0..1024 (derived each tick).
		static int DustLevel;				// Dust storm 0..1024 (derived each tick).
		static int DaylightLevel;			// Daylight 0 (night) .. 1024 (day).
		static int FlashSerial;				// Bumped whenever a lightning flash fires.
		static int FlashPeak;				// Strength 0..1024 of the latest flash.
};
