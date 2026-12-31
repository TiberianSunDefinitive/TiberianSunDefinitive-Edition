/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Atmosphere (atmosphere.h): the per-environment tables and the schedule.

#include "atmosphere.h"
#include "gaslook.h"
#include "weatherwind.h"
#include "atmosfeatures.h"
#include "transientmath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace {

using namespace Atmosphere;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

Clock Day_Clock(void)
{
	Clock c;
	c.DayFrames = 45.0f * 60.0f * FRAMES_PER_SECOND;
	c.StartHour = 8.0f;
	return c;
}

struct Census {
	float EventShare = 0.0f;
	float Seen[KIND_COUNT] = {};
	float NightSeen[KIND_COUNT] = {};
	float DaySeen[KIND_COUNT] = {};
	float DawnSeen[KIND_COUNT] = {};
	float MaxLevel = 0.0f;
	float NightHeat = 0.0f;
};

// Samples 30 game days of 45 minutes every 5 s.
Census Survey(Env env, Mode mode, std::uint32_t seed)
{
	Census c;
	Clock const clock = Day_Clock();
	int const step = 5 * FRAMES_PER_SECOND;
	int const total = 30 * 45 * 60 * FRAMES_PER_SECOND;
	int n = 0;
	int events = 0;
	for (int f = 0; f < total; f += step, n++) {
		State const s = Evaluate(env, mode, f, seed, clock, Override());
		if (s.Event != KIND_NONE) {
			events++;
			c.Seen[s.Event] += 1.0f;
			if (s.Night > 0.6f) c.NightSeen[s.Event] += 1.0f;
			if (s.Night < 0.2f) c.DaySeen[s.Event] += 1.0f;
			{
				float const hour = clock.Hour_At(f);
				if (hour >= 4.0f && hour < 8.0f) c.DawnSeen[s.Event] += 1.0f;
			}
			c.MaxLevel = std::max(c.MaxLevel, s.EventLevel);
			if (s.Night > 0.6f) c.NightHeat = std::max(c.NightHeat, s.Heat);
		}
	}
	c.EventShare = static_cast<float>(events) / static_cast<float>(n);
	return c;
}

void Test_Tables(void)
{
	for (int e = 0; e < ENV_COUNT; e++) {
		Profile const & p = Get_Profile(static_cast<Env>(e));
		int events = 0;
		bool sane = p.SlotSeconds > 3.0f * RAMP_SECONDS && p.EventChance > 0.0f && p.EventChance <= 0.9f;
		for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
			EventEntry const & en = p.Events[i];
			if (en.What == KIND_NONE) continue;
			events++;
			sane = sane && en.LevelLo >= 0.0f && en.LevelHi <= 1.0f && en.LevelLo <= en.LevelHi
				&& en.LengthLo > 0.0f && en.LengthLo <= en.LengthHi && en.LengthHi <= p.SlotSeconds - 2.0f * RAMP_SECONDS;
			float w = 0.0f;
			for (int k = 0; k < 4; k++) w += en.Weight[k];
			sane = sane && w > 0.0f;
		}
		std::printf("  %s: %d events, slot %.0f s\n", p.Name, events, p.SlotSeconds);
		Check(sane && events >= 3, "every profile has three or more events with sane ranges");
		Check(p.Dust[0].What == KIND_NONE || (p.Dust[0].Level > 0.0f && p.Dust[0].Level <= 0.5f), "a default dusting is light");
	}
}

void Test_Distinct(void)
{
	bool distinct = true;
	for (int a = 0; a < ENV_COUNT; a++) {
		for (int b = a + 1; b < ENV_COUNT; b++) {
			Profile const & pa = Get_Profile(static_cast<Env>(a));
			Profile const & pb = Get_Profile(static_cast<Env>(b));
			bool same_dust = pa.Dust[0].What != KIND_NONE && pa.Dust[0].What == pb.Dust[0].What && pa.Dust[1].What == pb.Dust[1].What;
			int shared = 0;
			int count_a = 0;
			for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
				if (pa.Events[i].What == KIND_NONE) continue;
				count_a++;
				for (int j = 0; j < ATMO_MAX_EVENTS; j++) {
					if (pa.Events[i].What == pb.Events[j].What) shared++;
				}
			}
			if (same_dust || shared * 2 > count_a) {
				distinct = false;
			}
		}
	}
	Check(distinct, "no two environments share a dusting or more than half of their events");
	bool colourful = true;
	for (int k = 1; k < KIND_COUNT; k++) {
		KindInfo const & ki = Kinds()[k];
		float const hi = std::max({ki.Rgb[0], ki.Rgb[1], ki.Rgb[2]});
		float const lo = std::min({ki.Rgb[0], ki.Rgb[1], ki.Rgb[2]});
		if (ki.Draw != STYLE_NONE && (hi - lo) < 0.10f) colourful = false;
		if (ki.Fog > 0.0f) {
			float const fh = std::max({ki.FogRgb[0], ki.FogRgb[1], ki.FogRgb[2]});
			float const fl = std::min({ki.FogRgb[0], ki.FogRgb[1], ki.FogRgb[2]});
			if ((fh - fl) < 0.10f) colourful = false;
		}
		if (ki.Fog > FOG_MAX) colourful = false;
	}
	Check(colourful, "every kind has a colour identity and fog stays within its cap");
}

void Test_Determinism(void)
{
	Clock const clock = Day_Clock();
	bool same = true;
	for (int f = 0; f < 200000; f += 777) {
		State const a = Evaluate(ENV_DESERT, MODE_VARIED, f, 1234u, clock, Override());
		State const b = Evaluate(ENV_DESERT, MODE_VARIED, f, 1234u, clock, Override());
		same = same && a.Event == b.Event && a.EventLevel == b.EventLevel && a.Gust == b.Gust;
	}
	Check(same, "the same inputs give the same state");
	bool differs = false;
	for (int f = 0; f < 200000 && !differs; f += 777) {
		State const a = Evaluate(ENV_DESERT, MODE_VARIED, f, 1234u, clock, Override());
		State const b = Evaluate(ENV_DESERT, MODE_VARIED, f, 99u, clock, Override());
		differs = a.Event != b.Event || a.Gust != b.Gust;
	}
	Check(differs, "another seed gives another sky");
}

void Test_Modes(void)
{
	Clock const clock = Day_Clock();
	State const off = Evaluate(ENV_TEMPERATE, MODE_OFF, 5000, 7u, clock, Override());
	Check(off.Event == KIND_NONE && off.DustLevel[0] == 0.0f && off.DustLevel[1] == 0.0f && off.Fog == 0.0f, "Off draws nothing");
	for (int e = 0; e < ENV_COUNT; e++) {
		Census l = Survey(static_cast<Env>(e), MODE_LIGHT, 11u);
		Census v = Survey(static_cast<Env>(e), MODE_VARIED, 11u);
		Census h = Survey(static_cast<Env>(e), MODE_HEAVY, 11u);
		std::printf("  %s: events %.0f%% / %.0f%% / %.0f%% of the time, strongest %.2f / %.2f / %.2f\n", Get_Profile(static_cast<Env>(e)).Name,
			l.EventShare * 100.0f, v.EventShare * 100.0f, h.EventShare * 100.0f, l.MaxLevel, v.MaxLevel, h.MaxLevel);
		Check(l.EventShare < v.EventShare && v.EventShare < h.EventShare, "Light has fewer events than Varied, Varied fewer than Heavy");
		Check(l.MaxLevel <= 0.55f + 1.0e-4f, "Light events stay mild");
		Check(l.EventShare < 0.35f, "Light is mostly the plain dusting");
	}
	State const light = Evaluate(ENV_TUNDRA, MODE_LIGHT, 100, 7u, clock, Override());
	Check(light.DustLevel[0] > 0.1f && light.DustLevel[0] <= 0.4f, "the default dusting is thin");
	State const heavy = Evaluate(ENV_TUNDRA, MODE_HEAVY, 100, 7u, clock, Override());
	Check(heavy.DustLevel[0] > light.DustLevel[0], "Heavy thickens the dusting");
}

void Test_Character(void)
{
	Census desert = Survey(ENV_DESERT, MODE_VARIED, 5u);
	Check(desert.NightHeat < 0.2f && desert.Seen[KIND_HEAT_SHIMMER] > 0.0f, "heat shimmer shows by day and is gone at night");
	Check(desert.NightSeen[KIND_DRY_LIGHTNING] >= desert.DaySeen[KIND_DRY_LIGHTNING], "dry lightning favours the night over the day");
	Check(desert.Seen[KIND_ACID_DRIZZLE] == 0.0f && desert.Seen[KIND_FLURRY] == 0.0f, "no drizzle or flurries in the desert");
	Census tundra = Survey(ENV_TUNDRA, MODE_VARIED, 5u);
	Check(tundra.Seen[KIND_ACID_DRIZZLE] == 0.0f && tundra.Seen[KIND_DUST_DEVIL] == 0.0f && tundra.Seen[KIND_SPINDRIFT] > 0.0f, "the tundra has spindrift and no rain or dust devils");
	Check(tundra.NightSeen[KIND_DIAMOND_DUST] >= tundra.DaySeen[KIND_DIAMOND_DUST], "diamond dust favours the night");
	Census temperate = Survey(ENV_TEMPERATE, MODE_VARIED, 5u);
	Check(temperate.Seen[KIND_GROUND_MIST] > 0.0f && temperate.Seen[KIND_ACID_SHOWER] > 0.0f, "the temperate theatre has mist and acid showers");
	Check(temperate.Seen[KIND_ACID_SHOWER] < temperate.Seen[KIND_ACID_DRIZZLE], "showers with thunder are rarer than drizzle");
	Check(Info(KIND_ACID_SHOWER).Strikes > 0.0f && Info(KIND_ACID_DRIZZLE).Strikes == 0.0f, "only the shower carries thunder");
	Census mutated = Survey(ENV_MUTATED, MODE_VARIED, 5u);
	Profile const & mut = Get_Profile(ENV_MUTATED);
	Check(mut.Dust[0].What == KIND_TIB_SPORES && mut.Dust[1].What == KIND_VINIFERA_SPORES && mut.Dust[1].Level < mut.Dust[0].Level, "mutated land dusts green Tiberium spores with rarer blue ones");
	bool lore_only = true;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		Kind const k = mut.Events[i].What;
		lore_only = lore_only && (k == KIND_NONE || k == KIND_TIB_GAS || k == KIND_SPORE_BLOOM || k == KIND_CRYSTAL_DUST || k == KIND_ION_CHARGE || k == KIND_TIB_HAZE || k == KIND_RAIN);
	}
	Check(lore_only, "mutated events are Tiberium gas, thick haze, spore blooms, crystal dust, ion charge and ordinary rain: no ash, embers, smog or sulphur");
	Check(mutated.Seen[KIND_ACID_DRIZZLE] == 0.0f && mutated.Seen[KIND_RAIN] > 0.0f && mutated.Seen[KIND_TIB_HAZE] > 0.0f && mutated.Seen[KIND_TIB_GAS] > 0.0f && mutated.Seen[KIND_ION_CHARGE] > 0.0f && mutated.Seen[KIND_CRYSTAL_DUST] > 0.0f, "mutated land has ordinary rain, not the temperate drizzle; haze, gas, crystal dust and ion charge all occur");
	KindInfo const & trn = Info(KIND_RAIN);
	KindInfo const & drz = Info(KIND_ACID_DRIZZLE);
	Check(trn.Draw == STYLE_RAIN && trn.Count > drz.Count && trn.SeaRain > drz.SeaRain && trn.Fog > 0.0f, "the rain is heavier than the drizzle and feeds the sea");
	Check(std::strcmp(trn.Name, "Rain") == 0 && !trn.Additive && trn.Rgb[2] >= trn.Rgb[0] && trn.Rgb[2] >= trn.Rgb[1] && trn.FogRgb[2] >= trn.FogRgb[1], "the rain is named Rain and is neutral water: not additive, never green, bluish grey");
	float rain_weight = 0.0f;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		EventEntry const & en = mut.Events[i];
		if (en.What == KIND_RAIN) rain_weight = en.Weight[0] + en.Weight[1] + en.Weight[2] + en.Weight[3];
	}
	Check(rain_weight >= 4.0f && mutated.Seen[KIND_RAIN] > mutated.Seen[KIND_ION_CHARGE] * 0.3f, "rain is a regular event of mutated land, not a rarity");
	Check(mutated.DawnSeen[KIND_TIB_GAS] > 0.0f, "Tiberium gas shows at dawn");
	Check(mutated.NightSeen[KIND_ION_CHARGE] >= mutated.DaySeen[KIND_ION_CHARGE], "ion charge favours the night");
	KindInfo const & gas = Info(KIND_TIB_GAS);
	Check(gas.FogRgb[1] > gas.FogRgb[0] && gas.FogRgb[0] > gas.FogRgb[2] && gas.Fog > 0.0f && gas.Look.Edge > 0.0f, "Tiberium gas is a toxic yellow-green with a darker olive core, not the orange of dust");
	KindInfo const & ion = Info(KIND_ION_CHARGE);
	Check(ion.Strikes > 3.0f && ion.Strikes <= 6.0f && ion.Fog <= 0.05f && ion.SeaRain == 0.0f, "ion charge is frequent silent flickers, short of a storm");
	float ion_weight = 0.0f;
	float other_weight = 0.0f;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		EventEntry const & en = mut.Events[i];
		float const w = en.Weight[0] + en.Weight[1] + en.Weight[2] + en.Weight[3];
		(en.What == KIND_ION_CHARGE ? ion_weight : other_weight) += w;
	}
	Check(ion_weight > 0.15f * (ion_weight + other_weight) && mut.Events[4].LevelHi <= 0.9f, "mutated ion charge is common but never a full storm");
	Check(Get_Profile(ENV_TEMPERATE).Haze == 0.0f && mut.Haze > 0.0f && mut.Haze <= 0.06f, "only mutated land has a standing rust veil, and it is thin enough to read units");
	Check(mut.HazeRgb[0] > mut.HazeRgb[1] && mut.HazeRgb[1] > mut.HazeRgb[2], "the standing haze is a rust-earth veil, not a thick green wash");
	Clock const noon{0.0f, 8.0f};
	Override const free_run;
	State const calm = Evaluate(ENV_MUTATED, MODE_LIGHT, 3, 5u, noon, free_run);
	Check(calm.Fog >= mut.Haze * 0.99f && calm.FogRgb[0] > calm.FogRgb[1], "the mutated baseline carries the rust haze before any event");
	State const temperate_calm = Evaluate(ENV_TEMPERATE, MODE_LIGHT, 3, 5u, noon, free_run);
	Check(temperate_calm.Fog == 0.0f, "other environments have no standing haze");
	KindInfo const & haze = Info(KIND_TIB_HAZE);
	Check(haze.Fog > 0.2f && haze.Fog <= 0.3f && haze.FogRgb[1] > haze.FogRgb[0] && haze.SeaRain == 0.0f, "thick Tiberium haze is a dense green fog");
	Check(Kind_From_Name("Ash fall") == KIND_NONE && Kind_From_Name("Ember drift") == KIND_NONE && Kind_From_Name("Sulphur haze") == KIND_NONE && Kind_From_Name("Tiberium gas") == KIND_TIB_GAS && Kind_From_Name("Tiberium haze") == KIND_TIB_HAZE, "the generic ash, ember and sulphur kinds are gone");
	bool complete = true;
	for (int e = 0; e < ENV_COUNT; e++) {
		Profile const & pe = Get_Profile(static_cast<Env>(e));
		complete = complete && pe.Name != nullptr && pe.SlotSeconds > 0.0f && Survey(static_cast<Env>(e), MODE_VARIED, 5u).EventShare > 0.0f;
	}
	Check(ENV_COUNT == 8 && complete, "eight environments each have a name, a schedule and events");
	Profile const & temp = Get_Profile(ENV_TEMPERATE);
	bool pollen = temp.Dust[0].What != KIND_NONE || temp.Dust[1].What != KIND_NONE;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) pollen = pollen || temp.Events[i].What == KIND_POLLEN;
	Check(!pollen, "the temperate air has no drifting pollen or other standing motes");
	bool motes = false;
	for (Env const env : {ENV_TAIGA, ENV_DESERT}) {
		Profile const & pr = Get_Profile(env);
		for (int d = 0; d < 2; d++) motes = motes || Info(pr.Dust[d].What).Draw == STYLE_MOTE;
		for (int i = 0; i < ATMO_MAX_EVENTS; i++) motes = motes || Info(pr.Events[i].What).Draw == STYLE_MOTE;
	}
	Check(!motes, "the taiga and the desert have no drifting round motes");
	Check(Info(mut.Dust[0].What).Draw == STYLE_MOTE, "mutated land keeps its spores");
	Census taiga = Survey(ENV_TAIGA, MODE_VARIED, 5u);
	Check(taiga.Seen[KIND_VALLEY_MIST] > 0.0f && taiga.Seen[KIND_SLEET] > 0.0f && taiga.Seen[KIND_WHITEOUT] == 0.0f, "the taiga has valley mist and sleet but no whiteout");
	Check(Get_Profile(ENV_DESERT).SlotSeconds < Get_Profile(ENV_TUNDRA).SlotSeconds, "the desert changes more often than the tundra");
	Census const coast = Survey(ENV_PACIFICNW, MODE_VARIED, 5u);
	Check(coast.Seen[KIND_RIVER_FOG] > 0.0f && coast.Seen[KIND_RAIN] > coast.Seen[KIND_SPORE_BLOOM] && coast.Seen[KIND_OLIVE_CHARGE] > 0.0f
		&& coast.Seen[KIND_ACID_SHOWER] == 0.0f && coast.Seen[KIND_ION_CHARGE] == 0.0f, "the Pacific Northwest has fog, long rain, spores and an olive charge");
	Check(coast.DawnSeen[KIND_RIVER_FOG] / 4.0f > coast.DaySeen[KIND_RIVER_FOG] / 8.0f, "its fog comes most at dawn");
	bool elsewhere = false;
	for (int e = 0; e < ENV_COUNT; e++) {
		for (EventEntry const & en : Get_Profile(static_cast<Env>(e)).Events) elsewhere = elsewhere || (e != ENV_PACIFICNW && en.What == KIND_POISON_GAS);
	}
	Check(coast.Seen[KIND_POISON_GAS] > 0.0f && !elsewhere && Info(KIND_POISON_GAS).Fog == 0.0f, "and it alone has poison gas, which veils nothing but where it lies");
	KindInfo const & olive = Info(KIND_OLIVE_CHARGE);
	Check(olive.FogRgb[0] > olive.FogRgb[2] * 1.5f && olive.FogRgb[1] > olive.FogRgb[2] * 1.5f && olive.Look.FlashRgb[2] < olive.Look.FlashRgb[1], "its charge casts yellow-olive light");
}

void Test_Ramps(void)
{
	Clock const clock = Day_Clock();
	for (int e = 0; e < ENV_COUNT; e++) {
		Profile const & p = Get_Profile(static_cast<Env>(e));
		int const slot_frames = static_cast<int>(p.SlotSeconds * FRAMES_PER_SECOND);
		float prev = 0.0f;
		float worst = 0.0f;
		bool edges_zero = true;
		for (int f = 0; f < slot_frames * 60; f++) {
			State const s = Evaluate(static_cast<Env>(e), MODE_HEAVY, f, 3u, clock, Override());
			worst = std::max(worst, std::fabs(s.EventLevel - prev));
			prev = s.EventLevel;
			if (f % slot_frames == 0 && s.EventLevel > 0.0f) edges_zero = false;
		}
		Check(edges_zero, "no event is running at a slot edge");
		Check(worst < 4.0f / (RAMP_SECONDS * FRAMES_PER_SECOND), "event levels change smoothly");
	}
}

void Test_Override(void)
{
	Clock const clock = Day_Clock();
	Override pin;
	pin.What = KIND_OCHRE_STORM;
	pin.Level = 0.7f;
	State const s = Evaluate(ENV_TUNDRA, MODE_LIGHT, 3000, 1u, clock, pin);
	Check(s.Event == KIND_OCHRE_STORM && std::fabs(s.EventLevel - 0.7f) < 1.0e-6f, "a map can pin an event and its level");
	Check(s.Fog > 0.0f && s.SeaDust > 0.0f, "a pinned event feeds fog and the sea");
	State const off = Evaluate(ENV_TUNDRA, MODE_OFF, 3000, 1u, clock, pin);
	Check(off.Event == KIND_NONE, "Off wins over a map's pin");
	Override quiet;
	quiet.Quiet = true;
	bool none = true;
	for (int f = 0; f < 300000; f += 300) {
		none = none && Evaluate(ENV_DESERT, MODE_HEAVY, f, 2u, clock, quiet).Event == KIND_NONE;
	}
	Check(none, "a quiet scenario keeps only the dusting");
	Check(Kind_From_Name("Dust Devil") == KIND_DUST_DEVIL && Kind_From_Name("dust_devil") == KIND_DUST_DEVIL && Kind_From_Name("nonsense") == KIND_NONE, "kind names parse");
	Check(Env_From_Name("Desert", ENV_TEMPERATE) == ENV_DESERT && Env_From_Name("PacificNW", ENV_TEMPERATE) == ENV_PACIFICNW
		&& Env_From_Name("Tokyo", ENV_TEMPERATE) == ENV_TOKYO && Env_From_Name("x", ENV_TAIGA) == ENV_TAIGA, "environment names parse");
}

void Test_Resolve_And_Hooks(void)
{
	Check(Resolve_Env(-1, -1, ENV_TEMPERATE) == ENV_TEMPERATE && Resolve_Env(-1, -1, ENV_TUNDRA) == ENV_TUNDRA
		&& Resolve_Env(-1, -1, ENV_PACIFICNW) == ENV_PACIFICNW, "a plain theatre has its own environment");
	Check(Resolve_Env(-1, 3, ENV_TEMPERATE) == ENV_DESERT && Resolve_Env(ENV_TAIGA, 3, ENV_TEMPERATE) == ENV_TAIGA, "a biome in the file, then an explicit request, win");
	Check(Resolve_Env(9, 9, ENV_TEMPERATE) == ENV_TEMPERATE, "out of range values fall back to the theatre");
	Check(Resolve_Env(-1, 0, ENV_TUNDRA) == ENV_TUNDRA && Resolve_Env(-1, 1, ENV_TUNDRA) == ENV_TAIGA
		&& Resolve_Env(-1, 2, ENV_TEMPERATE) == ENV_TEMPERATE && Resolve_Env(-1, 3, ENV_TEMPERATE) == ENV_DESERT
		&& Resolve_Env(-1, 4, ENV_TEMPERATE) == ENV_MUTATED && Resolve_Env(-1, 5, ENV_PACIFICNW) == ENV_PACIFICNW
		&& Resolve_Env(-1, 6, ENV_TOKYO) == ENV_TOKYO && Resolve_Env(-1, 7, ENV_TEMPERATE) == ENV_BADLANDS,
		"every RandomMap biome 0..7 resolves deterministically");
	Check(Storm_Suppression(0.0f) == 1.0f && Storm_Suppression(1.0f) == 0.0f && Storm_Suppression(0.5f) < 1.0f, "a storm hides the atmosphere");
	Clock const clock = Day_Clock();
	bool bounded = true;
	for (int e = 0; e < ENV_COUNT; e++) {
		for (int f = 0; f < 400000; f += 411) {
			State const s = Evaluate(static_cast<Env>(e), MODE_HEAVY, f, 8u, clock, Override());
			bounded = bounded && s.SeaWind >= 0.0f && s.SeaWind <= 1.0f && s.SeaRain <= 1.0f && s.SeaDust <= 1.0f && s.Fog <= FOG_MAX && s.Heat <= 3.0f && s.Gust >= 0.0f && s.Gust <= 1.0f;
		}
	}
	Check(bounded, "fog, heat, gust and the sea inputs stay in range");
	Override shower;
	shower.What = KIND_ACID_SHOWER;
	shower.Level = 1.0f;
	State const rain = Evaluate(ENV_TEMPERATE, MODE_VARIED, 0, 1u, clock, shower);
	Check(rain.SeaRain > 0.4f && rain.Strikes > 0.0f, "acid showers roughen the sea and carry thunder");
	State const noclock = Evaluate(ENV_DESERT, MODE_VARIED, 0, 1u, Clock(), Override());
	Check(noclock.Night < 0.1f, "a map without a clock is at noon");
}

// The moonlight that lets the dark ground of the Pacific Northwest be read, and how much of it each brightness takes.
void Test_Moonlight(void)
{
	Clock noon = Day_Clock();
	noon.StartHour = 12.0f;
	Clock midnight = Day_Clock();
	midnight.StartHour = 0.0f;
	State const day = Evaluate(ENV_PACIFICNW, MODE_VARIED, 0, 1u, noon, Override());
	State const night = Evaluate(ENV_PACIFICNW, MODE_VARIED, 0, 1u, midnight, Override());
	Check(day.MoonLift[0] == 0.0f && day.MoonLift[1] == 0.0f && day.MoonLift[2] == 0.0f, "no moonlight is added by day");
	Check(night.MoonLift[1] > 0.0f && night.MoonLift[2] > night.MoonLift[0] && night.MoonLift[2] > night.MoonLift[1], "at night it is, cool and silvery");
	State const storm = Apply_Storm(night, 1.0f, 0.0f);
	Check(storm.MoonLift[1] > 0.0f && storm.MoonLift[1] < night.MoonLift[1], "a storm's clouds let a part of it through");
	State const plain = Evaluate(ENV_PACIFICNW, MODE_OFF, 0, 1u, midnight, Override());
	Check(plain.MoonLift[1] > 0.0f && plain.MoonLift[1] < night.MoonLift[1] && plain.GradeMix == 0.0f && Evaluate(ENV_PACIFICNW, MODE_OFF, 0, 1u, noon, Override()).MoonLift[1] == 0.0f,
		"it is there with the atmosphere off too, at night only");
	bool others = true;
	for (int e = 0; e < ENV_COUNT; e++) {
		if (e != ENV_PACIFICNW && e != ENV_TOKYO) {
			State const s = Evaluate(static_cast<Env>(e), MODE_VARIED, 0, 1u, midnight, Override());
			others = others && s.MoonLift[0] == 0.0f && s.MoonLift[1] == 0.0f && s.MoonLift[2] == 0.0f && Get_Profile(static_cast<Env>(e)).TiberiumLess == 0.0f;
		}
	}
	Check(others, "the nights of the other environments stay as they are");
	Check(Get_Profile(ENV_PACIFICNW).TiberiumLess > 0.0f && Get_Profile(ENV_PACIFICNW).TiberiumLess < 0.8f, "Tiberium's light reaches less far there");

	bool rising = true;
	float before = 0.0f;
	for (int i = 0; i <= 255; i++) {
		float const luma = static_cast<float>(i) / 255.0f;
		float const added = MoonLiftLook::Added(luma, 0.0f);
		float const shown = luma + added * night.MoonLift[2];
		rising = rising && added >= 0.0f && added <= luma && (i == 0 || shown > before);
		before = shown;
	}
	Check(rising, "a brighter place stays the brighter one under it");
	Check(MoonLiftLook::Added(0.08f, 0.05f) > 0.0f && MoonLiftLook::Added(0.08f, 0.3f) == 0.0f && MoonLiftLook::Added(0.5f, 0.0f) == 0.0f, "what Tiberium dyes or a lamp lights takes none");
}

void Test_Round2(void)
{
	// Round 2 (critic of the first runtime shots): visible events, a bank style for mists, per-environment light.
	KindInfo const & whiteout = Info(KIND_WHITEOUT);
	Check(whiteout.Fog >= 0.45f && whiteout.FogRgb[2] >= whiteout.FogRgb[0] && whiteout.Look.Len > 0.0f, "a whiteout is a cool muted veil of wind-driven streaks");
	bool banks = true;
	Kind const mists[] = {KIND_ICE_FOG, KIND_VALLEY_MIST, KIND_GROUND_MIST, KIND_TIB_GAS, KIND_RIVER_FOG, KIND_MIRE_GAS};
	for (Kind k : mists) {
		banks = banks && Info(k).Draw == STYLE_BANK && Info(k).Fog >= 0.08f && Info(k).Count > 0.0f;
	}
	Check(banks, "mists and gas are low soft banks with a real veil");
	Check(Info(KIND_ACID_SHOWER).Alpha >= 0.5f && Info(KIND_ACID_SHOWER).Look.Len >= 2.0f && Info(KIND_ACID_SHOWER).Look.Flash >= 0.12f && Info(KIND_ACID_SHOWER).Look.Flash <= 0.2f, "an acid shower has long, strong streaks and a flash you can see");
	Check(Info(KIND_DRY_LIGHTNING).Look.Flash >= 0.15f && Info(KIND_ION_CHARGE).Look.Flash >= 0.15f, "dry lightning and ion charge flash visibly");
	Check(Info(KIND_HEAT_SHIMMER).Heat > 1.0f && Info(KIND_HEAT_SHIMMER).Fog > 0.0f, "heat shimmer warps more than the hour's own heat and carries a warm haze");
	KindInfo const & devil = Info(KIND_DUST_DEVIL);
	Check(devil.Count > 0.0f && devil.Count <= 256.0f && devil.Alpha < 0.2f && devil.Speed > 0.0f,
		"the dust devil lofts a small number of translucent wisps");
	Check(Layer_Wanted(KIND_DUST_DEVIL, 1.0f, 0.15f) == Layer_Wanted(KIND_DUST_DEVIL, 1.0f, 1.1f)
		&& Layer_Wanted(KIND_DUST_DEVIL, 0.0f, 1.0f) == 0, "zoom preserves the density of the local dust cloud");
	Clock const day = Day_Clock();
	State const mut_noon = Evaluate(ENV_MUTATED, MODE_LIGHT, 100, 7u, day, Override());
	State const tun_noon = Evaluate(ENV_TUNDRA, MODE_LIGHT, 100, 7u, day, Override());
	Check(mut_noon.GradeMix > 0.9f && mut_noon.GradeSun[0] > mut_noon.GradeSun[2] + 0.4f && mut_noon.GradeSky[2] > mut_noon.GradeSky[1] && mut_noon.GradeSky[1] >= mut_noon.GradeSky[0] && mut_noon.Desat >= 0.24f && mut_noon.HazeFog > 0.02f && mut_noon.HazeFog <= 0.06f, "mutated land is graded rust-amber in the light and cool slate in the shade, bleached and thinly hazed");
	Check(tun_noon.Desat == 0.0f && tun_noon.GradeSun[0] <= 1.05f && tun_noon.GradeSun[2] >= 0.95f, "the tundra stays clean and cool-neutral without amber blowout");
	bool desert_night_warm = true;
	for (int f = 0; f < 40500; f += 337) {
		State const s = Evaluate(ENV_DESERT, MODE_LIGHT, f, 7u, day, Override());
		if (s.Night > 0.9f) desert_night_warm = desert_night_warm && s.GradeMix > 0.8f && s.GradeSky[0] > s.GradeSky[1];
	}
	Check(desert_night_warm, "the desert night is graded amber and violet");
	Check(Evaluate(ENV_MUTATED, MODE_OFF, 100, 7u, day, Override()).GradeMix == 0.0f, "Off applies no grade");
	State const storm = Apply_Storm(mut_noon, 1.0f, 1.0f);
	Check(storm.GradeMix == 0.0f && storm.HazeFog == 0.0f, "a storm takes the grade and haze with it");
}

void Test_Round3(void)
{
	// Round 3 (second critic): night grades per environment, a teal taiga, visible glints, rain splashes, crystal shards.
	Clock const day = Day_Clock();
	State tundra_night;
	State taiga_night;
	for (int f = 0; f < 40500; f += 337) {
		State const a = Evaluate(ENV_TUNDRA, MODE_LIGHT, f, 7u, day, Override());
		State const b = Evaluate(ENV_TAIGA, MODE_LIGHT, f, 7u, day, Override());
		if (a.Night > 0.9f) { tundra_night = a; taiga_night = b; }
	}
	Check(tundra_night.Night > 0.9f && taiga_night.GradeSky[1] > taiga_night.GradeSky[0] && tundra_night.GradeSky[0] > taiga_night.GradeSky[0] + 0.2f, "the tundra night is a silver violet and the taiga night a teal, so they differ");
	Check(Get_Profile(ENV_TAIGA).Haze > 0.0f && Get_Profile(ENV_TAIGA).HazeRgb[1] > Get_Profile(ENV_TAIGA).HazeRgb[0], "the taiga carries a teal air in every hour");
	Check(Info(KIND_DIAMOND_DUST).Draw == STYLE_GLINT && Info(KIND_DIAMOND_DUST).Count >= 1000.0f, "diamond dust is many small glints, enough to read on night snow");
	Check(Info(KIND_RAIN).Look.Splash > 0.0f && Info(KIND_RAIN).Size < 1.0f, "rain falls as plain thin streaks and splashes where it lands");
	Check(Info(KIND_CRYSTAL_DUST).Draw == STYLE_SHARD && Info(KIND_SPORE_BLOOM).Look.Cluster > 0.0f, "crystal dust is angular shards and spore blooms gather in clouds");
	Check(Get_Profile(ENV_MUTATED).Dim == 0.0f && Get_Profile(ENV_MUTATED).Desat >= 0.24f, "the mutated lands keep full directional sun contrast while bleaching dead ground");
}

void Test_Execution(void)
{
	// Particle execution: small, soft, sized for the world, layered in depth, and the pool large enough for the denser fields.
	bool small = true;
	bool shaped = true;
	for (int k = 1; k < KIND_COUNT; k++) {
		KindInfo const & ki = Info(static_cast<Kind>(k));
		if (ki.Draw == STYLE_NONE) continue;
		if (ki.Draw == STYLE_BANK || ki.Draw == STYLE_DEVIL) continue;
		small = small && ki.Size * DEPTH_SIZE_HI <= MAX_POINT_RADIUS;
		shaped = shaped && ki.Size > 0.0f;
	}
	Check(small && shaped, "no flake, mote, streak or glint is larger than a few pixels at its nearest");
	Check(Info(KIND_DUST_DEVIL).Size > MAX_POINT_RADIUS && Info(KIND_DUST_DEVIL).Size < 18.0f, "dust wisps overlap across the core");
	Check(Info(KIND_WHITEOUT).Size <= 1.2f && Info(KIND_WET_SNOW).Size <= 1.8f && Info(KIND_SPINDRIFT).Size <= 1.0f, "blizzard and snow are small flakes");
	bool pool_ok = true;
	for (int k = 1; k < KIND_COUNT; k++) {
		pool_ok = pool_ok && Info(static_cast<Kind>(k)).Count <= static_cast<float>(ATMO_LAYER_POOL) * 1.3f;
	}
	Check(pool_ok && ATMO_LAYER_POOL + 4000 <= ATMO_POOL, "the pool holds the densest field of one layer at the largest view");
	Check(Info(KIND_WHITEOUT).Count >= 16000.0f && Info(KIND_WHITEOUT).Count > Info(KIND_WET_SNOW).Count, "the whiteout is the densest field of small flakes");

	Check(Depth_Size(0.0f) < Depth_Size(1.0f) && Depth_Speed(0.0f) < Depth_Speed(1.0f) && Depth_Alpha(0.0f) < Depth_Alpha(1.0f), "near particles are larger, faster and stronger than far ones");
	Check(Depth_Size(0.0f) == DEPTH_SIZE_LO && Depth_Size(1.0f) == DEPTH_SIZE_HI && Depth_Size(5.0f) == DEPTH_SIZE_HI, "depth is clamped");
	Check(Depth_Alpha(1.0f) <= 1.5f && Depth_Alpha(0.0f) >= 0.5f, "far particles stay faintly visible");

	// Motion blur follows the velocity: faster is longer, and never shorter than the floor.
	float const slow = Blur_Length(10.0f, 20.0f, 1.0f, 2.0f);
	float const fast = Blur_Length(200.0f, 300.0f, 1.0f, 2.0f);
	Check(fast > slow && slow >= 2.0f && Blur_Length(0.0f, 0.0f, 1.0f, 2.0f) == 2.0f, "a streak is as long as the particle travels in the exposure");
	Check(std::fabs(Blur_Length(0.0f, 100.0f, 1.0f, 0.0f) - 100.0f * EXPOSURE_S) < 1e-4f && Blur_Length(0.0f, 100.0f, 2.0f, 0.0f) > Blur_Length(0.0f, 100.0f, 1.0f, 0.0f), "the blur length is speed times the exposure");
	Check(Blur_Length(0.0f, Info(KIND_RAIN).Speed, 1.0f, 3.0f) < 40.0f, "rain is a streak, not a line across the view");

	Check(Devil_Radius(0.0f) > Devil_Radius(DEVIL_HEIGHT_PX) && Devil_Radius(DEVIL_HEIGHT_PX) > Devil_Radius(22.0f),
		"the widest sweep of sand stays on the ground and the core loosens aloft");
	Check(Devil_Density(0.0f) > 0.99f && Devil_Density(DEVIL_HEIGHT_PX) < 0.01f && Devil_Density(DEVIL_HEIGHT_PX * 0.6f) < Devil_Density(DEVIL_HEIGHT_PX * 0.3f), "the dust thins towards the top");
	Check(Devil_Shade(0.0f) < Devil_Shade(DEVIL_HEIGHT_PX) && Devil_Shade(0.0f) >= 0.65f, "the foot keeps the warm colour of sand");

	// The default dusting costs about what it did: particles at a reference view (1700 x 1000 tactical of 3672 x 2128).
	float const area = 1700.0f * 1000.0f / (3672.0f * 2128.0f);
	for (int e = 0; e < ENV_COUNT; e++) {
		Profile const & pr = Get_Profile(static_cast<Env>(e));
		float count = 0.0f;
		for (int d = 0; d < 2; d++) count += Info(pr.Dust[d].What).Count * pr.Dust[d].Level * area;
		if (count == 0.0f) continue;
		Check(count > 20.0f && count < 400.0f, "the default dusting is a few hundred particles at most at 1080p");
	}
}

// The quad budget: a view of any size, with every event of every environment at level 100 and both dustings, stays in it.
void Test_Budget(void)
{
	Check(Quads_Per_Particle(KIND_WHITEOUT) == 2 && Quads_Per_Particle(KIND_WET_SNOW) == 1 && Quads_Per_Particle(KIND_DIAMOND_DUST) == 4
		&& Quads_Per_Particle(KIND_CRYSTAL_DUST) == 3 && Quads_Per_Particle(KIND_RAIN) == 1 && Quads_Per_Particle(KIND_DRY_LIGHTNING) == 0, "quads per particle follow the style and the outline");

	struct View { char const * name; int w; int h; };
	View const views[4] = {{"1080p", 1920, 1080}, {"1440p", 2560, 1440}, {"4K", 3840, 2160}, {"largest", 16384, 16384}};
	Check(View_Area(7680, 4320) == 1.1f && View_Area(16384, 16384) == 1.1f && View_Area(100, 100) == 0.15f, "a view larger than the reference holds at most 1.1 of its particles");

	int worst_quads[4] = {0, 0, 0, 0};
	float lowest_keep[4] = {1, 1, 1, 1};
	bool within = true;
	bool whole_at_1440 = true;
	for (int v = 0; v < 4; v++) {
		float const area = View_Area(views[v].w, views[v].h);
		for (int e = 0; e < ENV_COUNT; e++) {
			Profile const & pr = Get_Profile(static_cast<Env>(e));
			for (int ev = 0; ev < ATMO_MAX_EVENTS; ev++) {
				Kind const event = pr.Events[ev].What;
				if (event == KIND_NONE) {
					continue;
				}
				Kind const kinds[3] = {pr.Dust[0].What, pr.Dust[1].What, event};
				float const levels[3] = {pr.Dust[0].Level, pr.Dust[1].Level, 1.0f};
				int wanted[3];
				for (int i = 0; i < 3; i++) {
					wanted[i] = Layer_Wanted(kinds[i], levels[i], area);
				}
				float const keep = Budget_Keep(kinds, wanted);
				int quads = 0;
				for (int i = 0; i < 3; i++) {
					quads += static_cast<int>(static_cast<float>(wanted[i]) * keep) * Quads_Per_Particle(kinds[i]);
				}
				within = within && quads <= ATMO_QUAD_BUDGET && ATMO_QUAD_LIMIT * 4 * static_cast<int>(sizeof(float) * 12) < (64 << 20);
				worst_quads[v] = std::max(worst_quads[v], quads);
				lowest_keep[v] = std::min(lowest_keep[v], keep);
				if (v < 2 && keep < 1.0f) {
					whole_at_1440 = false;
				}
			}
		}
		std::printf("  %-8s area %.2f: most quads %5d, thinnest keep %.2f\n", views[v].name, area, worst_quads[v], lowest_keep[v]);
	}
	Check(within, "every event at level 100 with both dustings fits the budget at 1080p, 1440p, 4K and the largest frame");
	Check(whole_at_1440, "1080p and 1440p draw every particle (the budget never thins a view that already worked)");
	Check(lowest_keep[2] >= 0.80f && lowest_keep[3] >= 0.80f, "at 4K and above the densest event is thinned by a fifth at most and still draws");
	Check(worst_quads[3] >= worst_quads[2] && worst_quads[2] > worst_quads[1], "a larger view never draws fewer");

	// Thinning is even and never changes a field that fits.
	Kind const fit[3] = {KIND_FLURRY, KIND_NONE, KIND_RAIN};
	int const small[3] = {500, 0, 4000};
	Check(Budget_Keep(fit, small) == 1.0f, "a field within the budget is kept whole");
	Kind const dense[3] = {KIND_FLURRY, KIND_DIAMOND_DUST, KIND_WHITEOUT};
	int const big[3] = {4000, 6000, 64000};
	float const keep = Budget_Keep(dense, big);
	Check(keep < 1.0f && keep > 0.0f && static_cast<int>(4000 * keep) * 2 + static_cast<int>(6000 * keep) * 4 + static_cast<int>(64000 * keep) * 2 <= ATMO_QUAD_BUDGET, "a field beyond the budget is thinned to fit it, every layer by the same share");

	// The pool holds the thinned field, and one batch of quads stays inside the 16-bit indices.
	Check(4 * TransientBuf::MAX_QUADS_PER_BATCH <= 65535 && ATMO_QUAD_LIMIT >= ATMO_QUAD_BUDGET, "a batch of quads indexes within 16 bits");

	// The wrapped answer: bgfx rounds the used bytes up to the stride before clamping to the end of the buffer.
	uint32_t const buffer = 6u << 20;
	uint32_t const used = buffer - 16u;		// A frame that took all but the last 16 bytes.
	uint32_t const wrapped = TransientBuf::Bgfx_Avail(used, 4u, 72u, buffer);
	Check(wrapped > 4u, "bgfx answers a request past the used buffer end with a wrapped, far larger count");
	Check(TransientBuf::Sane_Avail(wrapped, 4u) == 0u && TransientBuf::Sane_Avail(3u, 4u) == 3u && TransientBuf::Sane_Avail(4u, 4u) == 4u, "a wrapped answer is refused and a real one is kept");
	Check(TransientBuf::Bgfx_Avail(0u, 6u, 20u, buffer) == 6u && TransientBuf::Bgfx_Avail(buffer - 48u, 4u, 48u, buffer) == 1u, "an answer within the buffer is exact");
}

// Mist and gas banks: world-sized under the camera zoom, never cut off at the view's edge, eased at the shroud.
void Test_Banks(void)
{
	auto near = [](float a, float b) { return std::fabs(a - b) < 0.0001f; };
	Check(near(Zoomed_View_Area(3400, 2064, 3400, 2064), View_Area(3400, 2064)), "an unzoomed view counts as before");
	Check(near(Zoomed_View_Area(1700, 1032, 3400, 2064), View_Area(3400, 2064) * 0.25f), "at zoom 2 the view holds a quarter of the particles, as it shows a quarter of the world");
	Check(near(Zoomed_View_Area(850, 516, 3400, 2064), View_Area(3400, 2064) / 16.0f) && Zoomed_View_Area(850, 516, 3400, 2064) < 0.15f, "at zoom 4 the density per world pixel holds below the 0.15 floor");
	Check(near(Zoomed_View_Area(1280, 720, 1280, 720), 0.15f), "a small unzoomed window keeps its floor");
	Check(near(Zoomed_View_Area(1700, 1032, 0, 0), View_Area(1700, 1032)), "an unknown screen counts the drawn view");

	Check(near(Wisp_Reach(0.0f), 1.0f) && near(Wisp_Reach(BANK_IRREGULARITY), 1.0f / 0.65f) && near(Wisp_Reach(5.0f), Wisp_Reach(0.6f)), "a wisp reaches 1 / (1 - 0.7 irregularity) radii");
	float const widest = Info(KIND_VALLEY_MIST).Size * 1.5f * Wisp_Reach(BANK_IRREGULARITY) + 1.5f;
	Check(Cull_Pad(widest) > widest && Cull_Pad(10.0f) == 240.0f, "a bank is dropped only past its widest reach; a small particle keeps the old 240 pixel pad");

	float shown = 0.0f;
	shown = Ease_Shown(shown, true, 0.0f);
	Check(shown == 0.0f, "paused (dt 0) a bank does not fade in");
	shown = Ease_Shown(shown, true, BANK_SHOW_SECONDS * 0.5f);
	Check(near(shown, 0.5f), "a bank fades in at a constant rate");
	shown = Ease_Shown(shown, true, BANK_SHOW_SECONDS);
	Check(shown == 1.0f, "and holds at full");
	shown = Ease_Shown(shown, false, BANK_SHOW_SECONDS * 0.25f);
	Check(near(shown, 0.75f), "over shroud it fades out the same way");
	shown = Ease_Shown(shown, false, 10.0f);
	Check(shown == 0.0f, "and is gone, never below zero");

	float const zpx = 12.0f / 104.0f;
	float z = 416.0f + 14.0f / zpx;
	float const next_z = Bank_Ease_Z(z, 0.0f, zpx, 0.5f);
	Check(next_z < z && next_z > 0.0f, "a bank drifting off a cliff over water glides down smoothly without popping");
	float const height_px = (next_z - 0.0f) * zpx;
	Check(near(Bank_Depth_Ground_Row(500.0f, 0.0f, height_px), 500.0f - height_px)
		&& Bank_Depth_Ground_Row(500.0f, 48.0f, -20.0f) == 500.0f,
		"bank depth tracks terrain surface over water and clamps below-cliff drift behind obstacles");
}

// Clustered Tiberium/flora motes stay invariant per revealed cell across shroud fraction and zoom; Pollen stays area/margin invariant across zoom.
void Test_Clustered_Shroud_And_Zoom_Invariance(void)
{
	auto near = [](float a, float b, float tol = 0.05f) { return std::fabs(a - b) <= tol; };
	int const full_w = 1920;
	int const full_h = 1080;
	float const area_1x = Zoomed_View_Area(full_w, full_h, full_w, full_h);
	float const area_2x = Zoomed_View_Area(full_w / 2, full_h / 2, full_w, full_h);
	float const area_4x = Zoomed_View_Area(full_w / 4, full_h / 4, full_w, full_h);

	// 1. Non-clustered Pollen keeps world density invariant across 1x, 2x, 4x and keeps cluster_prob == 0.
	float prob_pollen = 1.0f;
	int const pollen_1x = Clustered_Layer_Wanted(KIND_POLLEN, 1.0f, area_1x, 20, 150, 150, prob_pollen);
	int const pollen_2x = Clustered_Layer_Wanted(KIND_POLLEN, 1.0f, area_2x, 10, 38, 38, prob_pollen);
	int const pollen_4x = Clustered_Layer_Wanted(KIND_POLLEN, 1.0f, area_4x, 5, 10, 10, prob_pollen);
	Check(prob_pollen == 0.0f && pollen_1x > 0
		&& std::abs(pollen_2x * 4 - pollen_1x) <= 4
		&& std::abs(pollen_4x * 16 - pollen_1x) <= 16,
		"pollen keeps constant world density across 1x, 2x and 4x zoom");

	// 2. Clustered Spore bloom across shroud fractions: 100% revealed vs 10% revealed must not inflate revealed-cell density.
	float prob_100 = 0.0f;
	float prob_10 = 0.0f;
	float prob_0 = 1.0f;
	int const bloom_100 = Clustered_Layer_Wanted(KIND_SPORE_BLOOM, 1.0f, area_1x, 150, 150, 150, prob_100);
	int const bloom_10 = Clustered_Layer_Wanted(KIND_SPORE_BLOOM, 1.0f, area_1x, 15, 15, 150, prob_10);
	int const bloom_0 = Clustered_Layer_Wanted(KIND_SPORE_BLOOM, 1.0f, area_1x, 0, 0, 150, prob_0);
	float const clustered_100 = static_cast<float>(bloom_100) * prob_100;
	float const clustered_10 = static_cast<float>(bloom_10) * prob_10;
	Check(near(prob_100, 0.35f, 0.001f), "unshrouded large Tiberium field keeps 0.35 clustered share");
	Check(near(clustered_10 / 15.0f, clustered_100 / 150.0f, 0.1f),
		"10% revealed Tiberium field keeps the same clustered particle density per revealed cell as 100% revealed");
	Check(prob_0 == 0.0f && bloom_0 <= static_cast<int>(std::ceil(static_cast<float>(Layer_Wanted(KIND_SPORE_BLOOM, 1.0f, area_1x)) * CLUSTER_AMBIENT_SHARE)) + 1,
		"fully shrouded field spawns zero clustered particles (0 drawn under shroud)");

	// 3. Small 4-cell patch never absorbs the entire screen's clustered quota.
	float prob_small = 0.0f;
	int const bloom_small = Clustered_Layer_Wanted(KIND_TIB_DUST, 1.0f, area_1x, 4, 4, 4, prob_small);
	float const per_small_cell = (static_cast<float>(bloom_small) * prob_small) / 4.0f;
	Check(per_small_cell < 12.0f, "a small revealed Tiberium patch is capped per cell rather than concentrated to viewport count");

	// 4. Zoom 1x vs 2x on the same field density keeps per-cell clustered density constant.
	float prob_2x = 0.0f;
	int const bloom_2x = Clustered_Layer_Wanted(KIND_SPORE_BLOOM, 1.0f, area_2x, 38, 38, 38, prob_2x);
	float const clustered_2x = static_cast<float>(bloom_2x) * prob_2x;
	Check(near(clustered_2x / 38.0f, clustered_100 / 150.0f, 0.15f),
		"2x zoomed view keeps clustered density per revealed cell invariant with 1x");

	// 5. Horizontal spawn/cull bounds stay proportional to drawn view width at 1x, 2x and 4x zoom.
	float m1, p1, s1, z1, m2, p2, s2, z2, m4, p4, s4, z4;
	Zoomed_Atmo_Bounds(1920, 1080, 1920, 1080, 240.0f, m1, p1, s1, z1);
	Zoomed_Atmo_Bounds(960, 540, 1920, 1080, 240.0f, m2, p2, s2, z2);
	Zoomed_Atmo_Bounds(480, 270, 1920, 1080, 240.0f, m4, p4, s4, z4);
	Check(near(z1, 1.0f, 0.001f) && near(z2, 2.0f, 0.001f) && near(z4, 4.0f, 0.001f)
		&& near(p1 / 1920.0f, p2 / 960.0f, 0.001f) && near(p1 / 1920.0f, p4 / 480.0f, 0.001f)
		&& near(m1 / 1920.0f, m4 / 480.0f, 0.001f),
		"spawn and cull margins scale with zoom so zoomed views keep uniform pollen density");
}

bool Same_State(State const & a, State const & b)
{
	return std::memcmp(&a, &b, sizeof(State)) == 0;
}

void Test_Features(void)
{
	using namespace AtmosFeatures;
	Clock const clock = Day_Clock();
	unsigned const all = ALL_MASK;
	Check(all == 0xFFu && OPT_COUNT == 8, "eight options, all on by default");
	bool untouched = true;
	bool quiet_elsewhere = true;
	for (int env = 0; env < ENV_COUNT; env++) {
		for (int f = 0; f < 40000; f += 997) {
			State const s = Evaluate(static_cast<Env>(env), MODE_LIGHT, f, 31u, clock, Override());
			State none = s;
			Apply_Air(0u, static_cast<Env>(env), MODE_LIGHT, clock.Hour_At(f), none);
			untouched = untouched && Same_State(s, none);
			if (env != ENV_TEMPERATE && env != ENV_DESERT && env != ENV_BADLANDS && env != ENV_PACIFICNW && env != ENV_TOKYO) {
				State every = s;
				Apply_Air(all, static_cast<Env>(env), MODE_LIGHT, clock.Hour_At(f), every);
				quiet_elsewhere = quiet_elsewhere && Same_State(s, every);
				float const mix[4] = {0.0f, 1.0f, 0.0f, 0.0f};
				float p[GROUND_PARAMS];
				bool zero = !Ground_Params(all, static_cast<Env>(env), mix, 31u, 1.0f, p);
				for (float v : p) {
					zero = zero && v == 0.0f;
				}
				quiet_elsewhere = quiet_elsewhere && zero
					&& Glow_Share(all, static_cast<Env>(env), 0.0f) == 1.0f
					&& Dew_Wet(all, static_cast<Env>(env), 6.0f) == 0.0f && Dust_Film(all, static_cast<Env>(env), 12.0f) == 0.0f;
			}
		}
	}
	Check(untouched, "with every option off the atmosphere is unchanged");
	Check(quiet_elsewhere, "the options change nothing on Tundra, Taiga or Mutated");
	State fog = Evaluate(ENV_PACIFICNW, MODE_LIGHT, 0, 31u, Clock(), Override());
	Apply_Air(Bit(OPT_MIST) | Bit(OPT_SAND), ENV_PACIFICNW, MODE_LIGHT, 6.0f, fog);
	Check(fog.Dust[0] == KIND_PNW_SPORES && fog.Dust[1] == KIND_RIVER_FOG && fog.DustLevel[1] > 0.3f && Dew_Wet(all, ENV_PACIFICNW, 6.0f) > 0.0f
		&& Dust_Film(all, ENV_PACIFICNW, 12.0f) == 0.0f, "the Pacific Northwest takes Temperate's options, with river fog at dawn beside its canopy spores");

	State tky_dawn = Evaluate(ENV_TOKYO, MODE_LIGHT, 0, 31u, Clock(), Override());
	Apply_Air(Bit(OPT_MIST) | Bit(OPT_HAZE) | Bit(OPT_SAND), ENV_TOKYO, MODE_LIGHT, 6.0f, tky_dawn);
	float tky_ground[GROUND_PARAMS];
	float const day_mix_tky[4] = {0.0f, 1.0f, 0.0f, 0.0f};
	bool const tky_has_relief = Ground_Params(all, ENV_TOKYO, day_mix_tky, 31u, 1.0f, tky_ground);
	Check(tky_dawn.Dust[0] == KIND_AUTUMN_LEAVES && tky_dawn.Dust[1] == KIND_HARBOR_MIST && tky_dawn.DustLevel[1] > 0.3f
		&& tky_has_relief && tky_ground[0] > 0.0f && tky_ground[3] == 0.0f
		&& Glow_Share(all, ENV_TOKYO, 0.0f) == 1.0f && Dew_Wet(all, ENV_TOKYO, 6.0f) > 0.0f && Dust_Film(all, ENV_TOKYO, 12.0f) == 0.0f,
		"Tokyo takes clean Blue-Zone options: harbor mist, haze, relief and dew, with no swamp patches or mutated glow");

	State off = Evaluate(ENV_TEMPERATE, MODE_OFF, 3000, 31u, clock, Override());
	State off_on = off;
	Apply_Air(all, ENV_TEMPERATE, MODE_OFF, 7.0f, off_on);
	Check(Same_State(off, off_on), "Weather Off shows no air option");
	{
		unsigned const off_mask = Active_Mask(all, static_cast<int>(MODE_OFF));
		float const noon_mix[4] = {0.0f, 1.0f, 0.0f, 0.0f};
		float p[GROUND_PARAMS];
		Check(off_mask == 0u && Active_Mask(all, static_cast<int>(MODE_LIGHT)) == all
			&& Glow_Share(off_mask, ENV_TEMPERATE, 0.0f) == 1.0f && Glow_Share(off_mask, ENV_DESERT, 0.0f) == 1.0f
			&& Dew_Wet(off_mask, ENV_TEMPERATE, 6.0f) == 0.0f && Dust_Film(off_mask, ENV_DESERT, 12.0f) == 0.0f
			&& !Ground_Params(off_mask, ENV_DESERT, noon_mix, 31u, 1.0f, p) && p[0] == 0.0f && p[3] == 0.0f,
			"Weather Off shows no ground option (glow, dew, dust, relief, patches)");
	}

	State t = Evaluate(ENV_TEMPERATE, MODE_LIGHT, 0, 31u, Clock(), Override());
	t.Fog = 0.0f;
	Apply_Air(Bit(OPT_HAZE), ENV_TEMPERATE, MODE_LIGHT, 12.0f, t);
	Check(std::fabs(t.Fog - HAZE_TEMPERATE) < 1.0e-5f && t.HazeFog > 0.0f && t.FogRgb[2] > t.FogRgb[0], "haze: a thin cool veil on Temperate");
	State d = Evaluate(ENV_DESERT, MODE_LIGHT, 0, 31u, Clock(), Override());
	d.Fog = 0.0f;
	Apply_Air(Bit(OPT_HAZE) | Bit(OPT_SAND), ENV_DESERT, MODE_LIGHT, 12.0f, d);
	Check(d.FogRgb[0] > d.FogRgb[2] && (d.Dust[0] == KIND_SAND_DRIFT || d.Dust[1] == KIND_SAND_DRIFT), "haze and sand: a warm veil and sand drift on Desert");
	State dawn = Evaluate(ENV_TEMPERATE, MODE_LIGHT, 0, 31u, Clock(), Override());
	State noon = dawn;
	Apply_Air(Bit(OPT_MIST), ENV_TEMPERATE, MODE_LIGHT, 6.0f, dawn);
	Apply_Air(Bit(OPT_MIST), ENV_TEMPERATE, MODE_LIGHT, 13.0f, noon);
	Check(dawn.Dust[0] == KIND_GROUND_MIST && dawn.DustLevel[0] > 0.3f && noon.DustLevel[0] == 0.0f, "mist: banks at dawn, none at noon");
	Check(Info(KIND_SAND_DRIFT).Draw == STYLE_WIND_STREAK && Kind_From_Name("sand drift") == KIND_SAND_DRIFT, "sand drift is a streak, not a mote");

	Check(Dew_Wet(Bit(OPT_DEW), ENV_TEMPERATE, 6.0f) > 0.3f && Dew_Wet(Bit(OPT_DEW), ENV_TEMPERATE, 13.0f) == 0.0f, "dew wets the ground at dawn only");
	Check(Dust_Film(Bit(OPT_DUST), ENV_DESERT, 13.0f) > Dust_Film(Bit(OPT_DUST), ENV_DESERT, 1.0f), "dust film is a day effect");
	Check(Glow_Share(Bit(OPT_GLOW), ENV_TEMPERATE, 0.0f) > 1.0f && Glow_Share(Bit(OPT_GLOW), ENV_TEMPERATE, 1.0f) == 1.0f, "glow lifts by day only");

	// Relief and Patches in the normal scene program, each with its own share.
	float const day[4] = {0.0f, 1.0f, 0.0f, 0.0f};
	float p[GROUND_PARAMS];
	Check(Ground_Params(Bit(OPT_PATCHES), ENV_TEMPERATE, day, 31u, 1.0f, p) && p[0] == 0.0f && p[3] == PATCH_SHARE * STRENGTH_PATCHES
		&& p[15] > 0.0f, "patches alone: their own share and no relief grade");
	Check(Ground_Params(Bit(OPT_RELIEF), ENV_DESERT, day, 31u, 1.0f, p) && p[0] == RELIEF_SHARE * STRENGTH_RELIEF && p[3] == 0.0f
		&& p[4] > p[6], "relief alone: the grade with warm gaps and no patches");
	Check(Ground_Params(Bit(OPT_RELIEF) | Bit(OPT_PATCHES), ENV_TEMPERATE, day, 31u, 1.0f, p) && p[0] == RELIEF_SHARE * STRENGTH_RELIEF
		&& p[3] == PATCH_SHARE * STRENGTH_PATCHES, "relief and patches: patches keep their own share beside relief");
	float half[GROUND_PARAMS];
	Ground_Params(Bit(OPT_RELIEF) | Bit(OPT_PATCHES), ENV_TEMPERATE, day, 31u, 0.5f, half);
	Check(std::fabs(half[0] - 0.5f * p[0]) < 1.0e-6f && std::fabs(half[3] - 0.5f * p[3]) < 1.0e-6f, "a director's storm takes its share of relief and patches");
	float same[GROUND_PARAMS];
	Ground_Params(Bit(OPT_PATCHES), ENV_TEMPERATE, day, 31u, 1.0f, same);
	Ground_Params(Bit(OPT_PATCHES), ENV_TEMPERATE, day, 32u, 1.0f, p);
	Check(same[12] != p[12] || same[13] != p[13], "the patches lie where the map's seed puts them");
	float const night[4] = {0.0f, 0.0f, 0.0f, 1.0f};
	Ground_Params(Bit(OPT_RELIEF) | Bit(OPT_PATCHES), ENV_TEMPERATE, night, 31u, 1.0f, p);
	Check(p[0] == RELIEF_SHARE * STRENGTH_RELIEF && std::fabs(p[2] - 0.15f) < 1.0e-6f && std::fabs(p[15] - 0.75f) < 1.0e-6f,
		"at night the gap tint and the patches' gain drop, the share stays");
	float const dawn_mix[4] = {1.0f, 0.0f, 0.0f, 0.0f};
	Ground_Params(Bit(OPT_RELIEF), ENV_DESERT, dawn_mix, 31u, 1.0f, p);
	Check(p[0] == RELIEF_SHARE * STRENGTH_RELIEF && p[2] == 1.0f, "relief keeps its full strength at dawn");

	// The strength is 100 percent: every option's constant is 1.
	bool unit = true;
	for (int i = 0; i < OPT_COUNT; i++) {
		unit = unit && Info(i).Strength == 1.0f;
	}
	Check(unit, "every option's strength is 100 percent");

	// One hour for every option: the drawn world's (look.Hour = u * 24 / 65536, noon without a day clock).
	Check(Feature_Hour(false, 0) == 12.0f && Feature_Hour(true, 0) == 0.0f && Feature_Hour(true, 16384) == 6.0f
		&& Feature_Hour(true, 49152) == 18.0f, "the options' hour is the drawn world's");
}

void Test_Gas_Look(void)
{
	using GasLook::Evaluate;
	using GasLook::Weights;

	Weights const f0 = Evaluate(true, false, false, false, 0.0f, 1.0f, 1.0f);
	Weights const f1 = Evaluate(true, false, false, false, 0.18f, 1.0f, 1.0f);
	Weights const f2 = Evaluate(true, false, false, false, 1.0f, 1.0f, 1.0f);
	Check(f0.CoreAlpha < f1.CoreAlpha && f1.CoreAlpha >= 0.87f && std::fabs(f2.CoreAlpha - 0.88f) < 1.0e-5f
		&& std::fabs(f2.FloorAlpha - 1.0f) < 1.0e-5f && f0.FloorScale < f2.FloorScale && f2.Erosion == 0.0f,
		"gas formation ramps core quickly, matches active stage cleanly, and keeps zero erosion");

	Weights const act = Evaluate(false, false, true, false, 0.5f, 0.5f, 1.0f);
	Check(act.FloorAlpha == 1.0f && act.CoreAlpha > 0.8f && act.Shimmer == 1.0f && act.MoteShare == 1.0f && act.Erosion == 0.0f,
		"gas active stage runs full skirt, core, shimmer, and motes");

	Weights const d_start = Evaluate(false, true, false, false, 0.0f, 1.0f, 1.0f);
	Check(std::fabs(d_start.CoreAlpha - act.CoreAlpha) < 1.0e-5f && std::fabs(d_start.FloorAlpha - act.FloorAlpha) < 1.0e-5f,
		"gas dissipation starts continuously from active stage values");

	Weights const d_mid = Evaluate(false, true, false, false, 0.65f, 0.35f, 1.0f);
	Weights const d_late = Evaluate(false, true, false, false, 0.85f, 0.15f, 1.0f);
	Check(d_mid.CoreAlpha <= 0.001f && d_mid.FloorAlpha > 0.5f && d_late.Erosion > d_mid.Erosion,
		"gas dissipation collapses core before floor miasma and increases erosion");

	Weights const d_dmg_active = Evaluate(false, true, true, false, 0.75f, 0.25f, 1.0f);
	Weights const d_dmg_end = Evaluate(false, true, true, false, 1.0f, 0.0f, 1.0f);
	Check(d_dmg_active.FloorAlpha >= 0.45f && d_dmg_active.Erosion <= 0.30f && d_dmg_end.FloorAlpha == 0.0f,
		"active damaging gas keeps floor while alive and fades to zero at death");

	Weights const weak = Evaluate(false, false, false, true, 0.5f, 0.5f, 1.0f);
	Check(weak.FloorAlpha < act.FloorAlpha && weak.CoreAlpha < act.CoreAlpha * 0.5f && weak.Shimmer < 0.5f && weak.MoteShare < 0.5f,
		"weak gas attenuates skirt, core, shimmer, and motes");

	Weights const day = Evaluate(false, false, false, false, 0.5f, 0.5f, 1.0f);
	Weights const night = Evaluate(false, false, false, false, 0.5f, 0.5f, 0.35f);
	Check(day.Darkness == 0.0f && night.Darkness > 0.8f,
		"gas night seam glow stays off in daylight and rises strongly at night");
}

void Test_Event_Weather_Inputs(void)
{
	State s;
	s.Event = KIND_NONE;
	s.EventLevel = 1.0f;
	WeatherInputs wi = Event_Weather_Inputs(s);
	Check(wi.Rain == 0.0f && wi.Snow == 0.0f && wi.Dust == 0.0f && !wi.Blizzard, "Event_Weather_Inputs is empty for KIND_NONE");

	s.Event = KIND_RAIN; s.EventLevel = 0.8f;
	wi = Event_Weather_Inputs(s);
	Check(wi.Rain > 0.5f && wi.CloudFloor > 0.5f && !wi.Blizzard, "KIND_RAIN feeds rain and cloud floor");

	s.Event = KIND_ACID_SHOWER; s.EventLevel = 1.0f;
	wi = Event_Weather_Inputs(s);
	Check(wi.Rain > 0.8f && wi.CloudFloor > 0.8f, "KIND_ACID_SHOWER feeds heavy rain and cloud floor");

	s.Event = KIND_WHITEOUT; s.EventLevel = 0.9f;
	wi = Event_Weather_Inputs(s);
	Check(wi.Snow > 0.8f && wi.Dust > 0.7f && wi.Wind > 0.7f && wi.Blizzard, "KIND_WHITEOUT feeds snow, dust, wind, and blizzard");

	s.Event = KIND_OCHRE_STORM; s.EventLevel = 0.8f;
	wi = Event_Weather_Inputs(s);
	Check(wi.Dust > 0.6f && wi.Wind > 0.5f && wi.Rain == 0.0f, "KIND_OCHRE_STORM feeds dust and wind without rain");

	s.Event = KIND_GROUND_MIST; s.EventLevel = 0.8f;
	wi = Event_Weather_Inputs(s);
	Check(wi.CloudFloor > 0.1f && wi.Rain == 0.0f && wi.Dust == 0.0f, "KIND_GROUND_MIST adds light cloud floor only");
}

}	// namespace

void Test_PacificNW_Suite(void)
{
	Profile const & pnw = Get_Profile(ENV_PACIFICNW);
	int count = 0;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		if (pnw.Events[i].What != KIND_NONE) count++;
	}
	Check(count == ATMO_MAX_EVENTS && pnw.Dust[0].What == KIND_PNW_SPORES && pnw.Dust[1].What == KIND_NONE && Info(KIND_PNW_SPORES).Look.Cluster > 0.0f,
		"Pacific Northwest fills all weather slots with clustered canopy spores and open dawn fog slot");
	Check(Info(KIND_RIVER_FOG).Fog >= 0.25f && Info(KIND_RIVER_FOG).Look.Edge > 0.0f,
		"river fog carries a rich veil and layered core");
	KindInfo const & squall = Info(KIND_COASTAL_SQUALL);
	State sq_state;
	sq_state.Event = KIND_COASTAL_SQUALL;
	sq_state.EventLevel = 1.0f;
	sq_state.SeaWind = squall.SeaWind;
	sq_state.SeaRain = squall.SeaRain;
	sq_state.Wind = squall.Wind;
	WeatherInputs const sq_wi = Event_Weather_Inputs(sq_state);
	Check(squall.Draw == STYLE_RAIN && squall.Strikes == 0.0f && squall.SeaWind >= 0.6f && squall.SeaRain >= 0.7f
		&& sq_wi.Rain >= 0.8f && sq_wi.Wind >= 0.65f && sq_wi.CloudFloor >= 0.85f,
		"coastal squall drives heavy rain, onshore wind, sea state and clouds without lightning");
	KindInfo const & mire = Info(KIND_MIRE_GAS);
	Check(mire.Draw == STYLE_BANK && mire.Alpha <= 0.22f && mire.Look.Cluster > 0.0f
		&& pnw.Events[4].What == KIND_MIRE_GAS && pnw.Events[4].Weight[3] > pnw.Events[4].Weight[1],
		"mire gas stays within the unit readability opacity cap and favours hollows and night");

	Clock dusk_clk;
	dusk_clk.DayFrames = 45.0f * 60.0f * FRAMES_PER_SECOND;
	dusk_clk.StartHour = 18.0f;
	State const pnw_dusk = Evaluate(ENV_PACIFICNW, MODE_VARIED, 0, 7u, dusk_clk, Override());
	State const pnw_noon = Evaluate(ENV_PACIFICNW, MODE_VARIED, 0, 7u, Clock(), Override());
	Check(pnw_dusk.GradeSun[0] > pnw_dusk.GradeSun[2] + 0.4f && pnw_dusk.GradeSky[2] > pnw_dusk.GradeSky[0] + 0.3f
		&& pnw_noon.GradeSun[1] > pnw_noon.GradeSun[0],
		"Pacific Northwest shifts from cool silver-green noon to a vibrant copper-and-indigo sunset");

	CoastalLook const other = Evaluate_Coastal_Look(ENV_TEMPERATE, pnw_dusk, 18.0f, 0.5f, 0.0f, 0.3f, 0.0f);
	CoastalLook const sunset = Evaluate_Coastal_Look(ENV_PACIFICNW, pnw_dusk, 18.0f, 0.2f, 0.0f, 0.3f, 0.0f);
	State olive_st = pnw_noon;
	olive_st.Event = KIND_OLIVE_CHARGE;
	olive_st.EventLevel = 0.9f;
	CoastalLook const charge = Evaluate_Coastal_Look(ENV_PACIFICNW, olive_st, 12.0f, 0.1f, 0.0f, 0.5f, 0.0f);
	Check(other.RichFog == 0.0f && other.Vibrance == 0.0f && other.OliveShift == 0.0f
		&& sunset.RichFog > 0.9f && sunset.Vibrance > 0.15f && sunset.FogHeightLo > 1.4f && sunset.FogHeightHi <= 0.25f
		&& sunset.FogSunRgb[0] > sunset.FogSunRgb[2] + 0.3f && charge.OliveShift > 0.4f,
		"coastal color-space look stays off elsewhere, boosts sunset vibrance/scatter and sours on olive charge");

	State const pnw_night = Evaluate(ENV_PACIFICNW, MODE_VARIED, 0, 7u, dusk_clk, Override());
	CoastalLook const dark = Evaluate_Coastal_Look(ENV_PACIFICNW, pnw_night, 23.0f, 0.8f, 0.0f, 0.3f, 0.0f);
	Check(dark.RichFog < 0.001f && Sunbreak_Rays(ENV_PACIFICNW, 0.8f, 0.0f, 0.3f, 0.2f, 0.0f, 0.0f, 0.0f) == 0.0f,
		"at full night the coastal fog and the sunbeams rest");

	float const r_other = Sunbreak_Rays(ENV_TEMPERATE, 0.8f, 0.0f, 0.3f, 0.1f, 1.0f, 0.0f, 0.0f);
	float const r_dry   = Sunbreak_Rays(ENV_PACIFICNW, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
	float const r_ion   = Sunbreak_Rays(ENV_PACIFICNW, 0.8f, 0.0f, 0.3f, 0.2f, 1.0f, 0.8f, 0.6f);
	float const r_break = Sunbreak_Rays(ENV_PACIFICNW, 0.8f, 0.0f, 0.32f, 0.1f, 1.0f, 0.0f, 0.0f);
	float const r_over  = Sunbreak_Rays(ENV_PACIFICNW, 0.8f, 0.0f, 0.68f, 0.035f, 1.0f, 0.0f, 0.0f);
	float const r_rain  = Sunbreak_Rays(ENV_PACIFICNW, 1.0f, 0.33f, 0.83f, 0.03f, 1.0f, 0.0f, 0.0f);
	float const r_dusk  = Sunbreak_Rays(ENV_PACIFICNW, 0.1f, 0.0f, 0.25f, 0.22f, 0.7f, 0.85f, 0.0f);
	Check(r_other == 0.0f && r_dry == 0.0f && r_ion == 0.0f && r_break > 0.5f && r_over > 0.5f && r_rain == 0.0f && r_dusk > 0.4f,
		"targeted sunbreak rays fire only in Pacific Northwest rain breaks and misty twilight");
}

void Test_Tokyo_Suite(void)
{
	Profile const & tky = Get_Profile(ENV_TOKYO);
	int count = 0;
	bool clean_blue_zone = true;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		Kind const k = tky.Events[i].What;
		if (k != KIND_NONE) {
			count++;
			if (k == KIND_TIB_SPORES || k == KIND_PNW_SPORES || k == KIND_SPORE_BLOOM || k == KIND_TIB_GAS
				|| k == KIND_MIRE_GAS || k == KIND_POISON_GAS || k == KIND_ION_CHARGE || k == KIND_OLIVE_CHARGE) {
				clean_blue_zone = false;
			}
		}
	}
	Check(count == 4 && clean_blue_zone && tky.Dust[0].What == KIND_AUTUMN_LEAVES && tky.Dust[1].What == KIND_NONE
		&& Info(KIND_AUTUMN_LEAVES).Draw == STYLE_LEAF && tky.Dim == 0.0f && tky.Desat == 0.0f,
		"Tokyo Blue Zone uses tumbling autumn leaves and clean coastal/typhoon weather with zero spores or gas");

	KindInfo const & rain = Info(KIND_AUTUMN_RAIN);
	KindInfo const & squall = Info(KIND_TYPHOON_SQUALL);
	State sq_st;
	sq_st.Event = KIND_TYPHOON_SQUALL;
	sq_st.EventLevel = 1.0f;
	sq_st.SeaWind = squall.SeaWind;
	sq_st.SeaRain = squall.SeaRain;
	sq_st.Wind = squall.Wind;
	WeatherInputs const sq_wi = Event_Weather_Inputs(sq_st);
	Check(rain.Draw == STYLE_RAIN && rain.Strikes == 0.0f && squall.Draw == STYLE_RAIN && squall.Strikes == 0.0f
		&& sq_wi.Rain >= 0.9f && sq_wi.Wind >= 0.75f && sq_wi.CloudFloor >= 0.9f,
		"Tokyo autumn rain and typhoon squall drive clean rain, wind and sea state with zero lightning");

	Clock dusk_clk;
	dusk_clk.DayFrames = 45.0f * 60.0f * FRAMES_PER_SECOND;
	dusk_clk.StartHour = 18.0f;
	Clock night_clk = dusk_clk;
	night_clk.StartHour = 23.0f;
	State const tky_noon = Evaluate(ENV_TOKYO, MODE_VARIED, 0, 11u, Clock(), Override());
	State const tky_dusk = Evaluate(ENV_TOKYO, MODE_VARIED, 0, 11u, dusk_clk, Override());
	State const tky_night = Evaluate(ENV_TOKYO, MODE_VARIED, 0, 11u, night_clk, Override());
	Check(tky_dusk.GradeSun[0] > tky_dusk.GradeSun[2] + 0.5f && tky_dusk.GradeSky[2] > tky_dusk.GradeSky[0] + 0.4f
		&& tky_night.WorldTint[2] > tky_night.WorldTint[0] && tky_night.MoonLift[2] > tky_night.MoonLift[0]
		&& tky_night.MoonLift[1] < Get_Profile(ENV_PACIFICNW).MoonLift[1],
		"Tokyo grades crisp autumn day, vermilion-indigo dusk, and deep navy-slate neon night");

	Override mist_ovr;
	mist_ovr.What = KIND_HARBOR_MIST;
	mist_ovr.Level = 1.0f;
	State const mist_dawn = Evaluate(ENV_TOKYO, MODE_VARIED, 0, 11u, Clock(), mist_ovr);
	State const mist_night = Evaluate(ENV_TOKYO, MODE_VARIED, 0, 11u, night_clk, mist_ovr);
	Check(mist_dawn.Fog > mist_night.Fog * 1.5f, "harbor mist thins at night so neon signage stays sharp");

	CoastalLook const tky_sunset = Evaluate_Coastal_Look(ENV_TOKYO, tky_dusk, 18.0f, 0.2f, 0.0f, 0.3f, 0.0f);
	CoastalLook const tky_dark = Evaluate_Coastal_Look(ENV_TOKYO, tky_night, 23.0f, 0.8f, 0.4f, 0.6f, 0.0f);
	Check(tky_sunset.RichFog > 0.9f && tky_sunset.Vibrance > 0.08f && tky_sunset.OliveShift == 0.0f
		&& tky_sunset.FogSunRgb[0] > tky_sunset.FogSunRgb[2] + 0.4f
		&& tky_dark.RichFog > 0.3f && tky_dark.OliveShift == 0.0f && tky_dark.FogSunRgb[2] > tky_dark.FogSunRgb[0],
		"Tokyo linear fog stays free of Yellow-Zone olive souring and uses vermilion dusk / navy night scatter");

	Check(Sunbreak_Rays(ENV_TOKYO, 0.8f, 0.0f, 0.35f, 0.12f, 1.0f, 0.0f, 0.0f) > 0.5f
		&& Sunbreak_Rays(ENV_TOKYO, 0.1f, 0.0f, 0.25f, 0.20f, 0.7f, 0.85f, 0.0f) > 0.4f
		&& Sunbreak_Rays(ENV_TOKYO, 0.8f, 0.0f, 0.3f, 0.2f, 0.0f, 0.0f, 0.0f) == 0.0f,
		"Tokyo fires targeted sunbreak rays on post-rain breaks and golden hour, never at night");
}

int main()
{
	using WeatherWind::Heading;
	using WeatherWind::Facing;
	Check(Facing(Heading(-1, 0, 0, 900)) == 2 && Facing(Heading(8, 0, 0, 900)) == 2, "Invalid map wind defaults east");
	Check(Facing(7680) == 0 && Facing(7679) == 7, "Wind rounds across north");
	bool valid = true;
	bool varied = false;
	bool changed = false;
	for (int base = 0; base < 8; ++base) {
		int previous = Heading(base, 42, 0, 900);
		valid &= Facing(previous) == base;
		for (int frame = 1; frame <= 18000; ++frame) {
			int const heading = Heading(base, 42, frame, 900);
			int const delta = std::abs(heading - previous);
			int const from_base = std::abs(heading - base * 1024);
			valid &= heading >= 0 && heading < 8192 && std::min(delta, 8192 - delta) <= 8;
			valid &= std::min(from_base, 8192 - from_base) <= 2048;
			int const mod = frame % 900;
			if (mod <= 675) {
				valid &= heading == Heading(base, 42, frame - mod, 900);
			}
			varied |= heading != Heading(base, 43, frame, 900);
			changed |= Facing(heading) != base;
			previous = heading;
		}
	}
	Check(valid && varied && changed, "Seeded wind holds steady, stays within 2 octants, and shifts smoothly");
	bool slow_ok = true;
	int prev_slow = Heading(2, 42, 0, 3600);
	for (int frame = 1; frame <= 14400; ++frame) {
		int const heading = Heading(2, 42, frame, 3600);
		int const delta = std::abs(heading - prev_slow);
		slow_ok &= std::min(delta, 8192 - delta) <= 2;
		int const mod = frame % 3600;
		if (mod <= 2700) {
			slow_ok &= heading == Heading(2, 42, frame - mod, 3600);
		}
		prev_slow = heading;
	}
	Check(slow_ok, "240s period wind holds 75% and steps <= 2 units per frame");
	Test_Features();
	Test_Tables();
	Test_Distinct();
	Test_Determinism();
	Test_Modes();
	Test_Character();
	Test_Ramps();
	Test_Override();
	Test_Resolve_And_Hooks();
	Test_Moonlight();
	Test_Round2();
	Test_Round3();
	Test_Execution();
	Test_Budget();
	Test_Banks();
	Test_Clustered_Shroud_And_Zoom_Invariance();
	Test_Gas_Look();
	Test_Event_Weather_Inputs();
	Test_PacificNW_Suite();
	Test_Tokyo_Suite();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
