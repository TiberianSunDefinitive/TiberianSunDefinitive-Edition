/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic regression & contract tests for GPU sprite/particle replacements (sprite_replace.h).

#include "sprite_replace.h"

#include <cmath>
#include <cstdio>

namespace {

int _Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		++_Failures;
	}
}

void Test_Bullet_Classification(void)
{
	using namespace SpriteReplace;

	// Hover MLRS & Artillery/Juggernaut retain priority.
	Check(Classify_Bullet("HoverMis", "DRAGON", false, true, 0) == BULLET_VIS_HOVER_ROCKET,
		"Hover MLRS rocket classifies as BULLET_VIS_HOVER_ROCKET");
	Check(Classify_Bullet("Ballistic", "120MM", false, false, 1) == BULLET_VIS_ARTY_155,
		"ShaderShellKind 1 preserves BULLET_VIS_ARTY_155");
	Check(Classify_Bullet("Ballistic2", "120MM", false, false, 2) == BULLET_VIS_JUGG_90,
		"ShaderShellKind 2 preserves BULLET_VIS_JUGG_90");

	// All DRAGON missiles, MISLMLTI, MISLCHEM, 120MM shells.
	char const * const dragons[] = {
		"AAHeatSeeker", "AAHeatSeeker2", "HeatSeeker", "BikeSeeker", "DualCluster", "FirehawkRocket"
	};
	for (char const * name : dragons) {
		BulletVisualKind const k = Classify_Bullet(name, "DRAGON", false, false, 0);
		Check(k == BULLET_VIS_DRAGON_MISSILE && Is_Trail_Bullet(k) && Marks_Trailer_Anim(k),
			name);
	}
	Check(Classify_Bullet("ModSeeker", "DRAGON", false, false, 0) == BULLET_VIS_DRAGON_MISSILE,
		"Any projectile with Image=DRAGON classifies as BULLET_VIS_DRAGON_MISSILE");

	Check(Classify_Bullet("MultiMissile", "MISLMLTI", false, false, 0) == BULLET_VIS_MULTI_MISSILE
		&& Marks_Trailer_Anim(BULLET_VIS_MULTI_MISSILE),
		"MISLMLTI / MultiMissile classifies with SMOKEY2 trailer suppression");
	Check(Classify_Bullet("ChemMissile", "MISLCHEM", false, false, 0) == BULLET_VIS_CHEM_MISSILE
		&& Marks_Trailer_Anim(BULLET_VIS_CHEM_MISSILE),
		"MISLCHEM / ChemMissile classifies with SMOKEY2 trailer suppression");
	Check(Classify_Bullet("Cannon", "120MM", false, false, 0) == BULLET_VIS_SHELL_120MM
		&& Is_Trail_Bullet(BULLET_VIS_SHELL_120MM),
		"120MM Cannon classifies as BULLET_VIS_SHELL_120MM");
	Check(Classify_Bullet("Cannon2", nullptr, false, false, 0) == BULLET_VIS_BOMB_120MM,
		"Cannon2 retains the bomb visual without a graphic name");
	Check(Classify_Bullet("Cannon2", "120MM", false, false, 0) == BULLET_VIS_BOMB_120MM,
		"Cannon2 takes precedence over the 120MM shell");
	Check(Is_Free_Fall_Bomb_Bullet("Cannon2") && !Is_Free_Fall_Bomb_Bullet("Cannon"),
		"Is_Free_Fall_Bomb_Bullet matches Cannon2 only");
	Check(Classify_Bullet("Cannon", "120MM", false, false, 0, true) == BULLET_VIS_BOMB_120MM,
		"Dropping 120MM has no tank trail");
	Check(Classify_Bullet("Other", "Unrelated", false, false, 0, true) == BULLET_VIS_NONE,
		"Unrelated dropping projectiles retain their own art");

	// TORPEDO, PULSBALL, CRYSTAL4.
	Check(Classify_Bullet("ProtonTorpedo", "TORPEDO", false, false, 0) == BULLET_VIS_TORPEDO_PLASMA,
		"ProtonTorpedo suppresses TORPEDO.SHP under Draw_Plasma");
	Check(Classify_Bullet("ProtonBlast", "TORPEDO", false, false, 0) == BULLET_VIS_TORPEDO_PLASMA,
		"ProtonBlast suppresses TORPEDO.SHP under Draw_Plasma");
	Check(Classify_Bullet("ProtonBlastAA", "TORPEDO", false, false, 0) == BULLET_VIS_TORPEDO_PLASMA,
		"ProtonBlastAA suppresses TORPEDO.SHP under Draw_Plasma");
	Check(Classify_Bullet("PulsPr", "PULSBALL", false, false, 0) == BULLET_VIS_PULSE_BALL,
		"PulsPr suppresses PULSBALL.SHP under Draw_Emp_Balls");
	Check(Classify_Bullet("DogShard", "CRYSTAL4", false, false, 0) == BULLET_VIS_CRYSTAL_SHARD,
		"DogShard suppresses CRYSTAL4.SHP under Draw_Bullet_Shards");

	// Invisible projectiles must never receive visual sprite replacement.
	Check(Classify_Bullet("DRAGON", "DRAGON", true, false, 0) == BULLET_VIS_NONE,
		"Invisible=yes projectiles never render shader sprite replacements");
}

void Test_Projectile_And_Fragment_Styles()
{
	using namespace SpriteReplace;
	struct Projectile {
		char const * Name;
		char const * Graphic;
		BulletVisualKind Kind;
		ProjectileStyle Style;
	};
	Projectile const cases[] = {
		{ "Lobbed", "DISCUS", BULLET_VIS_DISCUS, {5.4f, 2.7f, 22.0f, 0.76f, 0.80f, 0.86f} },
		{ "Lobbed2", "CANISTER", BULLET_VIS_CANISTER, {4.0f, 2.3f, 7.0f, 0.72f, 0.92f, 0.22f} },
		{ "WebCapsule", "WEB", BULLET_VIS_WEB, {3.6f, 3.2f, 0.0f, 0.62f, 0.91f, 1.0f} },
		{ "Cannon2", "120MM", BULLET_VIS_BOMB_120MM, {5.5f, 2.3f, 0.0f, 1.0f, 0.72f, 0.23f} }
	};
	for (auto const & test : cases) {
		bool const drops = test.Kind == BULLET_VIS_BOMB_120MM;
		auto const k = Classify_Bullet(test.Name, test.Graphic, false, false, 0, drops);
		Check(k == test.Kind && !Is_Trail_Bullet(k) && !Marks_Trailer_Anim(k)
			&& Classify_Bullet(test.Name, nullptr, false, false, 0) == k
			&& Classify_Bullet("Mod", test.Graphic, false, false, 0, drops) == k
			&& Classify_Bullet(test.Name, test.Graphic, true, false, 0, drops) == BULLET_VIS_NONE, test.Name);
		auto const s = Projectile_Style(k);
		Check(s.HalfLength == test.Style.HalfLength && s.HalfWidth == test.Style.HalfWidth && s.Spin == test.Style.Spin
			&& s.R == test.Style.R && s.G == test.Style.G && s.B == test.Style.B, test.Graphic);
	}
	Check(Projectile_Style(BULLET_VIS_SHELL_120MM).HalfLength == 0, "ordinary 120MM keeps trail dispatch");
	Check(Classify_Bullet("Disc", nullptr, false, false, 0) == BULLET_VIS_DISCUS, "Disc projectile classifies as BULLET_VIS_DISCUS");
	Check(Classify_Bullet("ClusterDiscProj", "DISC", false, false, 0) == BULLET_VIS_DISCUS, "the disc thrown out of a structure is a disc");

	char const * const flashes[] = {"MGUN-N", "MGUN-NE", "MGUN-E", "MGUN-SE", "MGUN-S", "MGUN-SW", "MGUN-W", "MGUN-NW"};
	for (uint8_t i = 0; i < 8; ++i) {
		auto const c = Classify_Anim(flashes[i], nullptr);
		auto const dir = Muzzle_Direction(c.SubKind);
		float const a = i * 0.7853981634f;
		Check(c.Kind == ANIM_REP_MUZZLE && c.SubKind == i && Classify_Anim(nullptr, flashes[i]).Kind == c.Kind
			&& std::fabs(dir.X - std::sin(a)) < 0.00001f && std::fabs(dir.Y + std::cos(a)) < 0.00001f, flashes[i]);
	}
	for (int i = 1; i <= 20; ++i) {
		bool const small = i > 10;
		int const n = small ? i - 10 : i;
		char name[16];
		std::snprintf(name, sizeof(name), "%s%d%s", n == 10 ? "DBRS" : "DBRIS", n, small ? "SM" : "LG");
		auto const c = Classify_Anim(name, nullptr);
		Check(c.Kind == ANIM_REP_METAL && c.SubKind == i && Classify_Anim("Mod", name).Kind == c.Kind
			&& Fragment_Half_Length(c) == (small ? 2.8f : 4.6f), name);
	}
	Check(Classify_Anim("dbris10lg", nullptr).SubKind == 10 && Classify_Anim(nullptr, "DBRIS10SM").SubKind == 20,
		"long tenth-pair aliases");
	auto const meteor = Classify_Anim(nullptr, "metdebri");
	Check(meteor.Kind == ANIM_REP_METEOR_SHARD && Fragment_Half_Length(meteor) == 5.0f, "METDEBRI crystal shard");
	Check(Classify_Anim("DBRIS0SM", nullptr).Kind == ANIM_REP_NONE && Classify_Anim("DBRIS1XX", nullptr).Kind == ANIM_REP_NONE
		&& Classify_Anim("MGUN-NNE", nullptr).Kind == ANIM_REP_NONE, "reject nearby names");
	Check(Dev_Slider_For_Anim(ANIM_REP_METAL) == SLIDER_COMBAT && Dev_Slider_For_Anim(ANIM_REP_MUZZLE) == SLIDER_COMBAT
		&& Dev_Slider_For_Anim(ANIM_REP_METEOR_SHARD) == SLIDER_COMBAT, "combat slider controls all new anims");
}

void Test_Anim_Classification(void)
{
	using namespace SpriteReplace;

	// Smoke & steam variants.
	Check(Classify_Anim("SMOKEY", nullptr).Kind == ANIM_REP_SMOKE
		&& Classify_Anim("SMOKEY", nullptr).SubKind == SMOKE_STYLE_LIGHT,
		"SMOKEY classifies as light billowing volumetric smoke");
	Check(Classify_Anim("SMOKEY2", nullptr).Kind == ANIM_REP_SMOKE,
		"SMOKEY2 classifies as smoke (deduped against IsGpuTrailer in anim.cpp)");
	Check(Classify_Anim("SGRYSMK1", nullptr).SubKind == SMOKE_STYLE_DARK,
		"SGRYSMK1 classifies as dark soot plume");
	Check(Classify_Anim("STEAMPUF", nullptr).SubKind == SMOKE_STYLE_STEAM,
		"STEAMPUF classifies as white vented steam");
	Check(Classify_Anim("SMOKLAND", nullptr).SubKind == SMOKE_STYLE_SIGNAL,
		"SMOKLAND classifies as LZ flare-lit signal smoke");
	Check(Classify_Anim("METSTRAL", nullptr).SubKind == SMOKE_STYLE_METEOR
		&& Classify_Anim("METLTRAL", nullptr).SubKind == SMOKE_STYLE_METEOR,
		"METSTRAL & METLTRAL classify as ember-lit meteor soot trails");

	// Water splashes & wakes.
	Check(Classify_Anim("H2O_EXP1", nullptr, true).Kind == ANIM_REP_WATER_SPLASH
		&& Classify_Anim("H2O_EXP1", nullptr, true).SubKind == 1,
		"H2O_EXP1 classifies as large water impact plume");
	Check(Classify_Anim("H2O_EXP2", nullptr, true).SubKind == 2
		&& Classify_Anim("H2O_EXP3", nullptr, true).SubKind == 3,
		"H2O_EXP2 & H2O_EXP3 classify with descending splash tiers");
	Check(Classify_Anim("WAKE1", nullptr).Kind == ANIM_REP_WAKE
		&& Classify_Anim("WAKE2", nullptr, false, true).Kind == ANIM_REP_WAKE,
		"WAKE1 & WAKE2 classify for water ripple/wake replacement");

	// Firestorm wall & Ion Cannon.
	Check(Classify_Anim("GAFSDF_A", nullptr).Kind == ANIM_REP_FIRESTORM_CURTAIN
		&& Classify_Anim("FSIDLE", nullptr).Kind == ANIM_REP_FIRESTORM_CURTAIN
		&& Classify_Anim("FSGRND", nullptr).Kind == ANIM_REP_FIRESTORM_CURTAIN,
		"Firestorm red-orange SHPs classify for suppression under blue GPU curtain");
	Check(Classify_Anim("FSAIR", nullptr).Kind == ANIM_REP_FIRESTORM_AIR,
		"FSAIR classifies for blue-white plasma barrier impact flash + sparks");
	Check(Classify_Anim("IONBEAM", nullptr).Kind == ANIM_REP_ION_BLAST
		&& Classify_Anim("RING1", nullptr).Kind == ANIM_REP_ION_BLAST,
		"IONBEAM & RING1 classify for Ion blast SHP suppression");

	// EMP, shock rings, drop pod landing, PULSBALL charge orb, Tiberium/flora/vein.
	Check(Classify_Anim("PULSEFX1", nullptr).Kind == ANIM_REP_EMP_PULSE
		&& Classify_Anim("PULSEFX2", nullptr).Kind == ANIM_REP_EMP_PULSE
		&& Classify_Anim("MEMPFX", nullptr).Kind == ANIM_REP_EMP_PULSE,
		"PULSEFX1, PULSEFX2 & MEMPFX classify for EMP pulse replacement");
	Check(Classify_Anim("EMP_FX01", nullptr).Kind == ANIM_REP_EMP_SPARKLE,
		"EMP_FX01 classifies for EMP stun crackling arcs");
	Check(Classify_Anim("PODRING", nullptr).Kind == ANIM_REP_POD_RING
		&& Classify_Anim("PODRING", nullptr).SubKind == 0,
		"PODRING classifies as atmosphere entry sky portal shockwave");
	Check(Classify_Anim("DROPLAND", "PODRING").Kind == ANIM_REP_POD_RING
		&& Classify_Anim("DROPLAND", "PODRING").SubKind == 1
		&& Classify_Anim("CARYLAND", "PODRING").SubKind == 2,
		"DROPLAND & CARYLAND classify as ground dust rotor rings (not sky portal)");
	Check(Classify_Anim("CLDRNGSM", nullptr).Kind == ANIM_REP_DUST_RING
		&& Classify_Anim("CLDRNGMD", nullptr).Kind == ANIM_REP_DUST_RING
		&& Classify_Anim("CLDRNGL1", nullptr).Kind == ANIM_REP_DUST_RING
		&& Classify_Anim("CLDRNGL2", nullptr).Kind == ANIM_REP_DUST_RING,
		"CLDRNGSM/MD/L1/L2 classify as procedural dust ring waves");
	Check(Classify_Anim("DROPEXP", nullptr).Kind == ANIM_REP_DROP_LANDING
		&& Classify_Anim("DROPPOD", nullptr).Kind == ANIM_REP_DROP_LANDING
		&& Classify_Anim("DROPPOD2", nullptr).Kind == ANIM_REP_DROP_LANDING,
		"DROPEXP / DROPPOD* classify for drop pod landing retro-blast flare");
	Check(Classify_Anim("PULSBALL", nullptr).Kind == ANIM_REP_PULSBALL_CHARGE,
		"PULSBALL anim classifies for crackling EMP charge orb");
	Check(Classify_Anim("TWINKLE1", nullptr).Kind == ANIM_REP_TWINKLE
		&& Classify_Anim("TWINKLE2", nullptr).Kind == ANIM_REP_TWINKLE
		&& Classify_Anim("TWINKLE3", nullptr).Kind == ANIM_REP_TWINKLE,
		"TWINKLE1..3 classify as HDR Tiberium crystal glints");
	Check(Classify_Anim("TREESPRD", nullptr).Kind == ANIM_REP_TREESPORE,
		"TREESPRD classifies as blossom tree glowing spore burst");
	Check(Classify_Anim("VEINATAC", nullptr).Kind == ANIM_REP_VEIN_ATTACK,
		"VEINATAC classifies as toxic vein spore/tendril cloud");

	// Weapon/warhead fireball explosions (tiered by blast radius).
	char const * const fireballs[] = {
		"EXPLOSML", "EXPLOMED", "EXPLOLRG",
		"TWLT026", "TWLT036", "TWLT050", "TWLT070", "TWLT070T", "TWLT100", "TWLT100I",
		"S_BRNL20", "S_BRNL30", "S_BRNL40", "S_BRNL58", "DEFD_EXP"
	};
	for (char const * name : fireballs) {
		AnimClassification const c = Classify_Anim(name, nullptr);
		Check(c.Kind == ANIM_REP_EXPLOSION_FIREBALL && c.SubKind >= 20 && c.SubKind <= 100, name);
	}
	Check(Classify_Anim("TWLT026", nullptr).SubKind < Classify_Anim("TWLT050", nullptr).SubKind
		&& Classify_Anim("TWLT050", nullptr).SubKind < Classify_Anim("TWLT100", nullptr).SubKind,
		"Fireball blast tiers scale monotonically from TWLT026 to TWLT100");

	// Concussive billowing smoke/dirt bursts (including Juggernaut ARTYHE).
	char const * const smoke_bursts[] = {
		"XGRYSML1", "XGRYSML2", "XGRYMED1", "XGRYMED2", "ARTYHE",
		"S_TUMU22", "S_TUMU30", "S_TUMU42", "S_TUMU60",
		"S_BANG16", "S_BANG24", "S_BANG34", "S_BANG48", "DIRTEXPL"
	};
	for (char const * name : smoke_bursts) {
		AnimClassification const c = Classify_Anim(name, nullptr);
		Check(c.Kind == ANIM_REP_EXPLOSION_SMOKE_PUFF && (c.SubKind & 0x7Fu) >= 16, name);
	}
	Check(Classify_Anim("ARTYHE", "XGRYMED1").Kind == ANIM_REP_EXPLOSION_SMOKE_PUFF,
		"Juggernaut ARTYHE (with Image=XGRYMED1) classifies as concussive smoke burst");

	// AP/kinetic impact sparks.
	char const * const sparks[] = { "S_CLSN16", "S_CLSN22", "S_CLSN30", "S_CLSN42", "S_CLSN58" };
	for (char const * name : sparks) {
		AnimClassification const c = Classify_Anim(name, nullptr);
		Check(c.Kind == ANIM_REP_EXPLOSION_SPARK && c.SubKind >= 16, name);
	}

	// Toxic-lime chemical splash.
	Check(Classify_Anim("CHEMSPLT", nullptr).Kind == ANIM_REP_CHEM_SPLASH,
		"CHEMSPLT classifies as procedural toxic-lime splash spray");
}

void Test_Fallback_And_DevLook_Gating(void)
{
	using namespace SpriteReplace;

	Check(!Should_Replace(false, 1.0f, 1000, 1),
		"Fallback: legacy SHP/pixel renders when GpuCfx_Recording() is false");
	Check(!Should_Replace(true, 0.0f, 1000, 1),
		"Fallback: legacy SHP/pixel renders when Dev_Look(group) <= 0");
	Check(!Should_Replace(true, 1.0f, 3, 4),
		"Fallback: legacy SHP/pixel renders when remaining quad budget is below need");
	Check(Should_Replace(true, 1.0f, 4, 4),
		"Active: GPU shader replaces legacy SHP/pixel when recording, DevLook>0, and within cap");

	Check(Dev_Slider_For_Anim(ANIM_REP_WATER_SPLASH) == SLIDER_WATER
		&& Dev_Slider_For_Anim(ANIM_REP_WAKE) == SLIDER_WATER,
		"Water splashes and wakes gate on DEVLOOK_WATER");
	Check(Dev_Slider_For_Anim(ANIM_REP_TWINKLE) == SLIDER_TIBERIUM
		&& Dev_Slider_For_Anim(ANIM_REP_TREESPORE) == SLIDER_TIBERIUM
		&& Dev_Slider_For_Anim(ANIM_REP_VEIN_ATTACK) == SLIDER_TIBERIUM,
		"TWINKLE, TREESPRD, VEINATAC gate on DEVLOOK_TIBERIUM");
	Check(Dev_Slider_For_Anim(ANIM_REP_FIRESTORM_CURTAIN) == SLIDER_FIRE,
		"Firestorm barrier sprite suppression gates on DEVLOOK_FIRE");
	Check(Dev_Slider_For_Anim(ANIM_REP_EXPLOSION_FIREBALL) == SLIDER_COMBAT
		&& Dev_Slider_For_Anim(ANIM_REP_EXPLOSION_SMOKE_PUFF) == SLIDER_COMBAT
		&& Dev_Slider_For_Anim(ANIM_REP_EXPLOSION_SPARK) == SLIDER_COMBAT
		&& Dev_Slider_For_Anim(ANIM_REP_CHEM_SPLASH) == SLIDER_COMBAT,
		"Procedural explosion, spark and chem splash replacements gate on DEVLOOK_COMBAT");
}

void Test_Strict_Game_Time_And_Spark_Math(void)
{
	using namespace SpriteReplace;

	// Paused: game frame and render_alpha stop changing -> zero delta regardless of wall clock.
	float const paused_t0 = Game_Elapsed_Seconds(120, 90, 0.25f, 15);
	float const paused_t1 = Game_Elapsed_Seconds(120, 90, 0.25f, 15);
	Check(paused_t0 == paused_t1 && std::fabs(paused_t0 - 2.0166667f) < 1e-4f,
		"Game_Elapsed_Seconds freezes identically when paused");

	// GameSpeed proportionality: advancing 30 ticks at 15 ticks/sec = 2.0 game seconds; 60 ticks = 4.0 game seconds.
	float const slow_dt = Game_Elapsed_Seconds(130, 100, 0.0f, 15) - Game_Elapsed_Seconds(100, 100, 0.0f, 15);
	float const fast_dt = Game_Elapsed_Seconds(160, 100, 0.0f, 15) - Game_Elapsed_Seconds(100, 100, 0.0f, 15);
	Check(std::fabs(fast_dt - 2.0f * slow_dt) < 1e-5f,
		"Game-time progression doubles when simulation advances 2x as many ticks");

	// Anim progress remains strictly paused when timer/alpha don't move, and progresses monotonically 0..1.
	float const a0 = Anim_Progress(0, 10, 4, 5, 0, 0.0f);
	float const a1 = Anim_Progress(5, 10, 2, 5, 0, 0.5f);
	float const a2 = Anim_Progress(9, 10, 0, 5, 0, 0.9f);
	Check(a0 >= 0.0f && a0 < a1 && a1 < a2 && a2 <= 1.0f,
		"Anim_Progress advances monotonically across stages and sub-tick fraction");

	// Velocity-stretched sparks & color preservation.
	float const len_slow = Spark_Streak_Length(0.0f, 0.0f, false);
	float const len_fast = Spark_Streak_Length(12.0f, -9.0f, false);
	float const len_large = Spark_Streak_Length(12.0f, -9.0f, true);
	Check(len_slow >= 1.4f && len_fast > len_slow && len_large >= len_fast,
		"Spark_Streak_Length stretches proportionally with velocity and size class");

	float ur = 0.0f, ug = 0.0f, ub = 0.0f, inten = 0.0f;
	Spark_Color_Intensity(40, 160, 255, ur, ug, ub, inten);
	Check(ub > ug && ug > ur && std::fabs(ub - 1.0f) < 1e-5f && std::fabs(inten - 1.0f) < 1e-5f,
		"Spark_Color_Intensity preserves cyan/blue hue for FirestormSpark");
}

} // namespace

int main()
{
	Test_Bullet_Classification();
	Test_Projectile_And_Fragment_Styles();
	Test_Anim_Classification();
	Test_Fallback_And_DevLook_Gating();
	Test_Strict_Game_Time_And_Spark_Math();
	std::printf("%s\n", _Failures == 0 ? "ALL PASSED" : "FAILURES");
	return _Failures == 0 ? 0 : 1;
}
