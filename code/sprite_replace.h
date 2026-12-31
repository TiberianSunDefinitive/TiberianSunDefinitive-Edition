/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// Pure render-side classification, gating, and game-time math for replacing
// remaining legacy combat, water, smoke, drop-pod, and Tiberium/flora sprites
// with procedural GPU shader shapes. Shared between shaderfx.cpp and unit tests.
namespace SpriteReplace {

inline bool Equals_No_Case(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		unsigned char const ca = static_cast<unsigned char>(*a);
		unsigned char const cb = static_cast<unsigned char>(*b);
		unsigned char const la = (ca >= 'A' && ca <= 'Z') ? static_cast<unsigned char>(ca + ('a' - 'A')) : ca;
		unsigned char const lb = (cb >= 'A' && cb <= 'Z') ? static_cast<unsigned char>(cb + ('a' - 'A')) : cb;
		if (la != lb) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

inline bool Contains_No_Case(char const * hay, char const * needle)
{
	if (hay == nullptr || needle == nullptr || *needle == '\0') {
		return false;
	}
	for (char const * p = hay; *p != '\0'; ++p) {
		char const * h = p;
		char const * n = needle;
		while (*h != '\0' && *n != '\0') {
			unsigned char const ch = static_cast<unsigned char>(*h);
			unsigned char const cn = static_cast<unsigned char>(*n);
			unsigned char const lh = (ch >= 'A' && ch <= 'Z') ? static_cast<unsigned char>(ch + ('a' - 'A')) : ch;
			unsigned char const ln = (cn >= 'A' && cn <= 'Z') ? static_cast<unsigned char>(cn + ('a' - 'A')) : cn;
			if (lh != ln) {
				break;
			}
			++h;
			++n;
		}
		if (*n == '\0') {
			return true;
		}
	}
	return false;
}

inline bool Match_Any(char const * ini_name, char const * graphic_name, char const * target)
{
	return Equals_No_Case(ini_name, target) || Equals_No_Case(graphic_name, target);
}

// Explicit visual classification for free-fall bomb projectiles whose configured Speed=0
// is overwritten with ballistic range speed by WeaponTypeClass::Init_Max_Speed().
inline bool Is_Free_Fall_Bomb_Bullet(char const * ini_name)
{
	return Equals_No_Case(ini_name, "Cannon2");
}

enum BulletVisualKind : uint8_t {
	BULLET_VIS_NONE = 0,
	BULLET_VIS_HOVER_ROCKET,
	BULLET_VIS_ARTY_155,
	BULLET_VIS_JUGG_90,
	BULLET_VIS_DRAGON_MISSILE,
	BULLET_VIS_MULTI_MISSILE,
	BULLET_VIS_CHEM_MISSILE,
	BULLET_VIS_SHELL_120MM,
	BULLET_VIS_TORPEDO_PLASMA,
	BULLET_VIS_PULSE_BALL,
	BULLET_VIS_CRYSTAL_SHARD,
	BULLET_VIS_DISCUS,
	BULLET_VIS_CANISTER,
	BULLET_VIS_WEB,
	BULLET_VIS_BOMB_120MM
};

inline BulletVisualKind Classify_Bullet(
	char const * ini_name,
	char const * graphic_name,
	bool invisible,
	bool is_hover_rocket,
	int shader_shell_kind,
	bool is_free_fall = false)
{
	if (invisible) {
		return BULLET_VIS_NONE;
	}
	if (Is_Free_Fall_Bomb_Bullet(ini_name) || (is_free_fall && Match_Any(ini_name, graphic_name, "120MM"))) {
		return BULLET_VIS_BOMB_120MM;
	}
	if (is_free_fall) {
		return BULLET_VIS_NONE;
	}
	if (is_hover_rocket) {
		return BULLET_VIS_HOVER_ROCKET;
	}
	if (shader_shell_kind == 1) {
		return BULLET_VIS_ARTY_155;
	}
	if (shader_shell_kind == 2) {
		return BULLET_VIS_JUGG_90;
	}
	// The disc thrown out of a garrisoned structure names a picture, DISC, that no archive holds.
	if (Equals_No_Case(ini_name, "Lobbed") || Match_Any(ini_name, graphic_name, "DISC") || Match_Any(ini_name, graphic_name, "DISCUS")) {
		return BULLET_VIS_DISCUS;
	}
	if (Equals_No_Case(ini_name, "Lobbed2") || Match_Any(ini_name, graphic_name, "CANISTER")) {
		return BULLET_VIS_CANISTER;
	}
	if (Equals_No_Case(ini_name, "WebCapsule") || Match_Any(ini_name, graphic_name, "WEB")) {
		return BULLET_VIS_WEB;
	}
	if (Match_Any(ini_name, graphic_name, "PulsPr")
		|| Match_Any(ini_name, graphic_name, "PULSBALL")
		|| Contains_No_Case(ini_name, "PulsPr")) {
		return BULLET_VIS_PULSE_BALL;
	}
	if (Match_Any(ini_name, graphic_name, "ProtonTorpedo")
		|| Match_Any(ini_name, graphic_name, "ProtonBlast")
		|| Match_Any(ini_name, graphic_name, "ProtonBlastAA")
		|| Match_Any(ini_name, graphic_name, "TORPEDO")
		|| Contains_No_Case(ini_name, "Proton")) {
		return BULLET_VIS_TORPEDO_PLASMA;
	}
	if (Match_Any(ini_name, graphic_name, "DogShard")
		|| Match_Any(ini_name, graphic_name, "CRYSTAL4")) {
		return BULLET_VIS_CRYSTAL_SHARD;
	}
	if (Match_Any(ini_name, graphic_name, "MultiMissile")
		|| Match_Any(ini_name, graphic_name, "MISLMLTI")) {
		return BULLET_VIS_MULTI_MISSILE;
	}
	if (Match_Any(ini_name, graphic_name, "ChemMissile")
		|| Match_Any(ini_name, graphic_name, "MISLCHEM")) {
		return BULLET_VIS_CHEM_MISSILE;
	}
	if (Match_Any(ini_name, graphic_name, "AAHeatSeeker")
		|| Match_Any(ini_name, graphic_name, "AAHeatSeeker2")
		|| Match_Any(ini_name, graphic_name, "HeatSeeker")
		|| Match_Any(ini_name, graphic_name, "BikeSeeker")
		|| Match_Any(ini_name, graphic_name, "DualCluster")
		|| Match_Any(ini_name, graphic_name, "FirehawkRocket")
		|| Match_Any(ini_name, graphic_name, "DRAGON")) {
		return BULLET_VIS_DRAGON_MISSILE;
	}
	if (Match_Any(ini_name, graphic_name, "Cannon")
		|| Match_Any(ini_name, graphic_name, "120MM")) {
		return BULLET_VIS_SHELL_120MM;
	}
	return BULLET_VIS_NONE;
}

struct ProjectileStyle {
	float HalfLength, HalfWidth, Spin;
	float R, G, B;
};

inline ProjectileStyle Projectile_Style(BulletVisualKind kind)
{
	switch (kind) {
		case BULLET_VIS_DISCUS: return { 5.4f, 2.7f, 22.0f, 0.76f, 0.80f, 0.86f };
		case BULLET_VIS_CANISTER: return { 4.0f, 2.3f, 7.0f, 0.72f, 0.92f, 0.22f };
		case BULLET_VIS_WEB: return { 3.6f, 3.2f, 0.0f, 0.62f, 0.91f, 1.0f };
		case BULLET_VIS_BOMB_120MM: return { 5.5f, 2.3f, 0.0f, 1.0f, 0.72f, 0.23f };
		default: return {};
	}
}

inline bool Is_Trail_Bullet(BulletVisualKind kind)
{
	switch (kind) {
		case BULLET_VIS_HOVER_ROCKET:
		case BULLET_VIS_ARTY_155:
		case BULLET_VIS_JUGG_90:
		case BULLET_VIS_DRAGON_MISSILE:
		case BULLET_VIS_MULTI_MISSILE:
		case BULLET_VIS_CHEM_MISSILE:
		case BULLET_VIS_SHELL_120MM:
			return true;
		default:
			return false;
	}
}

inline bool Marks_Trailer_Anim(BulletVisualKind kind)
{
	switch (kind) {
		case BULLET_VIS_HOVER_ROCKET:
		case BULLET_VIS_DRAGON_MISSILE:
		case BULLET_VIS_MULTI_MISSILE:
		case BULLET_VIS_CHEM_MISSILE:
		case BULLET_VIS_SHELL_120MM:
			return true;
		default:
			return false;
	}
}

enum AnimReplaceKind : uint8_t {
	ANIM_REP_NONE = 0,
	ANIM_REP_SMOKE,
	ANIM_REP_WATER_SPLASH,
	ANIM_REP_WAKE,
	ANIM_REP_FIRESTORM_CURTAIN,
	ANIM_REP_FIRESTORM_AIR,
	ANIM_REP_ION_BLAST,
	ANIM_REP_EMP_PULSE,
	ANIM_REP_EMP_SPARKLE,
	ANIM_REP_POD_RING,
	ANIM_REP_DUST_RING,
	ANIM_REP_DROP_LANDING,
	ANIM_REP_PULSBALL_CHARGE,
	ANIM_REP_TWINKLE,
	ANIM_REP_TREESPORE,
	ANIM_REP_VEIN_ATTACK,
	ANIM_REP_EXPLOSION_FIREBALL,
	ANIM_REP_EXPLOSION_SMOKE_PUFF,
	ANIM_REP_EXPLOSION_SPARK,
	ANIM_REP_CHEM_SPLASH,
	ANIM_REP_MUZZLE,
	ANIM_REP_METAL,
	ANIM_REP_METEOR_SHARD
};

enum SmokeStyle : uint8_t {
	SMOKE_STYLE_LIGHT = 0,
	SMOKE_STYLE_DARK,
	SMOKE_STYLE_STEAM,
	SMOKE_STYLE_SIGNAL,
	SMOKE_STYLE_METEOR
};

enum DevSliderGroup : uint8_t {
	SLIDER_COMBAT = 0,
	SLIDER_WATER,
	SLIDER_TIBERIUM,
	SLIDER_FIRE
};

struct AnimClassification {
	AnimReplaceKind Kind = ANIM_REP_NONE;
	uint8_t SubKind = 0;		// SmokeStyle, splash tier (1..3), dust ring tier (0..2), pod/rotor flag.
};

struct MuzzleDirection {
	float X, Y;
};

inline MuzzleDirection Muzzle_Direction(uint8_t facing)
{
	constexpr float d = 0.70710678f;
	constexpr MuzzleDirection directions[] = {
		{0, -1}, {d, -d}, {1, 0}, {d, d}, {0, 1}, {-d, d}, {-1, 0}, {-d, -d}
	};
	return directions[facing & 7];
}

inline AnimClassification Classify_Fragment_Or_Flash(char const * name)
{
	if (!name || !*name) return {};
	if (*name == 'M' || *name == 'm') {
		if (Equals_No_Case(name, "METDEBRI")) return { ANIM_REP_METEOR_SHARD, 0 };
		static constexpr char const * flashes[] = {
			"MGUN-N", "MGUN-NE", "MGUN-E", "MGUN-SE", "MGUN-S", "MGUN-SW", "MGUN-W", "MGUN-NW"
		};
		for (uint8_t i = 0; i < 8; ++i) {
			if (Equals_No_Case(name, flashes[i])) return { ANIM_REP_MUZZLE, i };
		}
	}
	if (*name == 'D' || *name == 'd') {
		// The tenth pair drops the I to fit the original eight-character stem.
		if (Equals_No_Case(name, "DBRS10LG") || Equals_No_Case(name, "DBRIS10LG")) return { ANIM_REP_METAL, 10 };
		if (Equals_No_Case(name, "DBRS10SM") || Equals_No_Case(name, "DBRIS10SM")) return { ANIM_REP_METAL, 20 };
		if (std::strlen(name) == 8 && name[5] >= '1' && name[5] <= '9') {
			char prefix[] = { name[0], name[1], name[2], name[3], name[4], 0 };
			if (Equals_No_Case(prefix, "DBRIS")) {
				if (Equals_No_Case(name + 6, "LG")) return { ANIM_REP_METAL, uint8_t(name[5] - '0') };
				if (Equals_No_Case(name + 6, "SM")) return { ANIM_REP_METAL, uint8_t(10 + name[5] - '0') };
			}
		}
	}
	return {};
}

inline float Fragment_Half_Length(AnimClassification cls)
{
	if (cls.Kind == ANIM_REP_METEOR_SHARD) return 5.0f;
	return cls.SubKind > 10 ? 2.8f : 4.6f;
}

inline AnimClassification Classify_Anim(
	char const * ini_name,
	char const * graphic_name,
	bool is_splash_rule = false,
	bool is_wake_rule = false,
	bool is_firestorm_curtain_rule = false,
	bool is_firestorm_air_rule = false,
	bool is_ion_rule = false,
	bool is_emp_sparkle_rule = false,
	bool is_drop_pod_mark_rule = false,
	bool is_atm_entry_rule = false,
	bool is_vein_attack_rule = false)
{
	if (is_ion_rule || Match_Any(ini_name, graphic_name, "IONBEAM") || Match_Any(ini_name, graphic_name, "RING1")) {
		return AnimClassification{ ANIM_REP_ION_BLAST, Match_Any(ini_name, graphic_name, "IONBEAM") ? uint8_t(1) : uint8_t(0) };
	}
	if (is_firestorm_air_rule || Match_Any(ini_name, graphic_name, "FSAIR")) {
		return AnimClassification{ ANIM_REP_FIRESTORM_AIR, 0 };
	}
	if (is_firestorm_curtain_rule
		|| Match_Any(ini_name, graphic_name, "GAFSDF_A")
		|| Match_Any(ini_name, graphic_name, "FSIDLE")
		|| Match_Any(ini_name, graphic_name, "FSGRND")) {
		uint8_t const sub = Match_Any(ini_name, graphic_name, "FSGRND") ? uint8_t(1) : uint8_t(0);
		return AnimClassification{ ANIM_REP_FIRESTORM_CURTAIN, sub };
	}
	if (Match_Any(ini_name, graphic_name, "PULSBALL")) {
		return AnimClassification{ ANIM_REP_PULSBALL_CHARGE, 0 };
	}
	if (Match_Any(ini_name, graphic_name, "PULSEFX1")
		|| Match_Any(ini_name, graphic_name, "PULSEFX2")
		|| Match_Any(ini_name, graphic_name, "MEMPFX")) {
		uint8_t const sub = Match_Any(ini_name, graphic_name, "PULSEFX1") ? uint8_t(1) : uint8_t(0);
		return AnimClassification{ ANIM_REP_EMP_PULSE, sub };
	}
	if (is_emp_sparkle_rule || Match_Any(ini_name, graphic_name, "EMP_FX01")) {
		return AnimClassification{ ANIM_REP_EMP_SPARKLE, 0 };
	}
	if (Match_Any(ini_name, graphic_name, "H2O_EXP1")) {
		return AnimClassification{ ANIM_REP_WATER_SPLASH, 1 };
	}
	if (Match_Any(ini_name, graphic_name, "H2O_EXP2")) {
		return AnimClassification{ ANIM_REP_WATER_SPLASH, 2 };
	}
	if (Match_Any(ini_name, graphic_name, "H2O_EXP3")) {
		return AnimClassification{ ANIM_REP_WATER_SPLASH, 3 };
	}
	if (is_splash_rule) {
		return AnimClassification{ ANIM_REP_WATER_SPLASH, 2 };
	}
	if (is_wake_rule || Match_Any(ini_name, graphic_name, "WAKE1") || Match_Any(ini_name, graphic_name, "WAKE2")) {
		uint8_t const sub = Match_Any(ini_name, graphic_name, "WAKE1") ? uint8_t(1) : uint8_t(2);
		return AnimClassification{ ANIM_REP_WAKE, sub };
	}
	if (Match_Any(ini_name, graphic_name, "DROPLAND") || Match_Any(ini_name, graphic_name, "CARYLAND")) {
		uint8_t const sub = Match_Any(ini_name, graphic_name, "CARYLAND") ? uint8_t(2) : uint8_t(1);
		return AnimClassification{ ANIM_REP_POD_RING, sub };
	}
	if (is_atm_entry_rule || Match_Any(ini_name, graphic_name, "PODRING")) {
		return AnimClassification{ ANIM_REP_POD_RING, 0 };
	}
	if (Match_Any(ini_name, graphic_name, "CLDRNGSM")) {
		return AnimClassification{ ANIM_REP_DUST_RING, 0 };
	}
	if (Match_Any(ini_name, graphic_name, "CLDRNGMD")) {
		return AnimClassification{ ANIM_REP_DUST_RING, 1 };
	}
	if (Match_Any(ini_name, graphic_name, "CLDRNGL1") || Match_Any(ini_name, graphic_name, "CLDRNGL2")) {
		return AnimClassification{ ANIM_REP_DUST_RING, 2 };
	}
	if (is_drop_pod_mark_rule
		|| Match_Any(ini_name, graphic_name, "DROPEXP")
		|| Match_Any(ini_name, graphic_name, "DROPPOD")
		|| Match_Any(ini_name, graphic_name, "DROPPOD2")
		|| Match_Any(ini_name, graphic_name, "DROPPODY")
		|| Match_Any(ini_name, graphic_name, "DROPPODY2")) {
		uint8_t const sub = Match_Any(ini_name, graphic_name, "DROPEXP") ? uint8_t(1) : uint8_t(0);
		return AnimClassification{ ANIM_REP_DROP_LANDING, sub };
	}
	if (Match_Any(ini_name, graphic_name, "SMOKEY") || Match_Any(ini_name, graphic_name, "SMOKEY2")) {
		return AnimClassification{ ANIM_REP_SMOKE, SMOKE_STYLE_LIGHT };
	}
	if (Match_Any(ini_name, graphic_name, "SGRYSMK1")) {
		return AnimClassification{ ANIM_REP_SMOKE, SMOKE_STYLE_DARK };
	}
	if (Match_Any(ini_name, graphic_name, "STEAMPUF")) {
		return AnimClassification{ ANIM_REP_SMOKE, SMOKE_STYLE_STEAM };
	}
	if (Match_Any(ini_name, graphic_name, "SMOKLAND")) {
		return AnimClassification{ ANIM_REP_SMOKE, SMOKE_STYLE_SIGNAL };
	}
	if (Match_Any(ini_name, graphic_name, "METSTRAL") || Match_Any(ini_name, graphic_name, "METLTRAL")) {
		return AnimClassification{ ANIM_REP_SMOKE, SMOKE_STYLE_METEOR };
	}
	if (Match_Any(ini_name, graphic_name, "TWINKLE1")
		|| Match_Any(ini_name, graphic_name, "TWINKLE2")
		|| Match_Any(ini_name, graphic_name, "TWINKLE3")) {
		return AnimClassification{ ANIM_REP_TWINKLE, 0 };
	}
	if (Match_Any(ini_name, graphic_name, "TREESPRD")) {
		return AnimClassification{ ANIM_REP_TREESPORE, 0 };
	}
	if (is_vein_attack_rule || Match_Any(ini_name, graphic_name, "VEINATAC")) {
		return AnimClassification{ ANIM_REP_VEIN_ATTACK, 0 };
	}
	if (Match_Any(ini_name, graphic_name, "CHEMSPLT")) {
		return AnimClassification{ ANIM_REP_CHEM_SPLASH, 0 };
	}
	auto const effect = Classify_Fragment_Or_Flash(ini_name);
	if (effect.Kind != ANIM_REP_NONE) return effect;
	auto const graphic = Classify_Fragment_Or_Flash(graphic_name);
	if (graphic.Kind != ANIM_REP_NONE) return graphic;
	// Tiered weapon/warhead fireball explosions (SubKind = blast diameter tier px).
	if (Match_Any(ini_name, graphic_name, "TWLT100") || Match_Any(ini_name, graphic_name, "TWLT100I")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 100 };
	}
	if (Match_Any(ini_name, graphic_name, "DEFD_EXP")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 74 };
	}
	if (Match_Any(ini_name, graphic_name, "EXPLOLRG")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 72 };
	}
	if (Match_Any(ini_name, graphic_name, "TWLT070") || Match_Any(ini_name, graphic_name, "TWLT070T")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 70 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BRNL58")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 58 };
	}
	if (Match_Any(ini_name, graphic_name, "TWLT050")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 50 };
	}
	if (Match_Any(ini_name, graphic_name, "EXPLOMED")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 46 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BRNL40")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 40 };
	}
	if (Match_Any(ini_name, graphic_name, "TWLT036")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 36 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BRNL30")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 30 };
	}
	if (Match_Any(ini_name, graphic_name, "EXPLOSML")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 28 };
	}
	if (Match_Any(ini_name, graphic_name, "TWLT026")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 26 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BRNL20")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_FIREBALL, 20 };
	}
	// Concussive billowing smoke/dirt bursts (SubKind bit 7 = dirt-kick style, low 7 bits = size tier px).
	if (Match_Any(ini_name, graphic_name, "DIRTEXPL")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, uint8_t(0x80u | 38u) };
	}
	if (Match_Any(ini_name, graphic_name, "ARTYHE")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 46 };
	}
	if (Match_Any(ini_name, graphic_name, "S_TUMU60")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 60 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BANG48")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 48 };
	}
	if (Match_Any(ini_name, graphic_name, "S_TUMU42")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 42 };
	}
	if (Match_Any(ini_name, graphic_name, "XGRYMED1") || Match_Any(ini_name, graphic_name, "XGRYMED2")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 40 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BANG34")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 34 };
	}
	if (Match_Any(ini_name, graphic_name, "S_TUMU30")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 30 };
	}
	if (Match_Any(ini_name, graphic_name, "XGRYSML1") || Match_Any(ini_name, graphic_name, "XGRYSML2")
		|| Match_Any(ini_name, graphic_name, "S_BANG24")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 24 };
	}
	if (Match_Any(ini_name, graphic_name, "S_TUMU22")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 22 };
	}
	if (Match_Any(ini_name, graphic_name, "S_BANG16")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SMOKE_PUFF, 16 };
	}
	// Crisp AP/kinetic impact sparks (SubKind = size tier px).
	if (Match_Any(ini_name, graphic_name, "S_CLSN58")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SPARK, 58 };
	}
	if (Match_Any(ini_name, graphic_name, "S_CLSN42")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SPARK, 42 };
	}
	if (Match_Any(ini_name, graphic_name, "S_CLSN30")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SPARK, 30 };
	}
	if (Match_Any(ini_name, graphic_name, "S_CLSN22")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SPARK, 22 };
	}
	if (Match_Any(ini_name, graphic_name, "S_CLSN16")) {
		return AnimClassification{ ANIM_REP_EXPLOSION_SPARK, 16 };
	}
	return AnimClassification{};
}

inline DevSliderGroup Dev_Slider_For_Anim(AnimReplaceKind kind)
{
	switch (kind) {
		case ANIM_REP_WATER_SPLASH:
		case ANIM_REP_WAKE:
			return SLIDER_WATER;
		case ANIM_REP_TWINKLE:
		case ANIM_REP_TREESPORE:
		case ANIM_REP_VEIN_ATTACK:
			return SLIDER_TIBERIUM;
		case ANIM_REP_FIRESTORM_CURTAIN:
			return SLIDER_FIRE;
		default:
			return SLIDER_COMBAT;
	}
}

inline bool Should_Replace(bool gpu_recording, float dev_look_value, int remaining_quads, int needed_quads = 1)
{
	if (!gpu_recording || dev_look_value <= 0.0f) {
		return false;
	}
	return remaining_quads >= std::max(needed_quads, 1);
}

// Strict game-time elapsed seconds between a start tick and the rendered interpolated tick.
// Freezes identically when paused (frame and render_alpha stop changing) and scales cleanly
// with GameSpeed (which advances ticks at the game's simulation rate).
inline float Game_Elapsed_Seconds(int frame, int start_frame, float render_alpha, int ticks_per_second)
{
	float const clamped_alpha = std::clamp(render_alpha, 0.0f, 1.0f);
	float const ticks = static_cast<float>(frame - start_frame) + clamped_alpha;
	return std::max(0.0f, ticks) / static_cast<float>(std::max(ticks_per_second, 1));
}

// Smooth [0..1] progress through a discrete StageClass animation using stage + sub-tick progress.
// Stays completely frozen when paused because stage/timer/alpha stop advancing.
inline float Anim_Progress(int stage, int stages, int timer, int rate, int start = 0, float render_alpha = 0.0f)
{
	int const total = std::max(stages, 1);
	if (total <= 1) {
		return 0.5f;
	}
	float sub = 0.0f;
	if (rate > 0) {
		float const elapsed_ticks = static_cast<float>(std::max(0, rate - timer)) + std::clamp(render_alpha, 0.0f, 1.0f);
		sub = std::clamp(elapsed_ticks / static_cast<float>(rate), 0.0f, 0.99f);
	}
	float const cur = static_cast<float>(std::max(0, stage - start)) + sub;
	return std::clamp(cur / static_cast<float>(total), 0.0f, 1.0f);
}

// Velocity-stretched spark tracer length in view pixels.
inline float Spark_Streak_Length(float screen_vx, float screen_vy, bool large)
{
	float const speed_px = std::sqrt(screen_vx * screen_vx + screen_vy * screen_vy);
	return std::clamp(speed_px * 0.65f, 1.4f, large ? 5.0f : 3.6f);
}

// Normalize an arbitrary 0..255 spark RGB triplet into unit hue + peak intensity [0..1].
inline void Spark_Color_Intensity(int red, int green, int blue, float & out_r, float & out_g, float & out_b, float & out_intensity)
{
	float const fr = std::clamp(static_cast<float>(red) / 255.0f, 0.0f, 1.0f);
	float const fg = std::clamp(static_cast<float>(green) / 255.0f, 0.0f, 1.0f);
	float const fb = std::clamp(static_cast<float>(blue) / 255.0f, 0.0f, 1.0f);
	float const peak = std::max({ fr, fg, fb, 0.001f });
	out_r = fr / peak;
	out_g = fg / peak;
	out_b = fb / peak;
	out_intensity = std::max({ fr, fg, fb });
}

} // namespace SpriteReplace
