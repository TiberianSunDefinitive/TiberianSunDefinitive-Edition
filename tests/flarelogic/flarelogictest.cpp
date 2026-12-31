/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "flarelogic.h"
#include "teambeacon_art.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int g_failed = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		g_failed++;
	}
}

void Test_Kinds_And_Parsing(void)
{
	using namespace FlareLogic;
	Check(!Is_Valid_Kind(0), "NONE is not a valid active flare kind");
	Check(Is_Valid_Kind(static_cast<uint8_t>(FlareKind::ILLUMINATION)), "ILLUMINATION valid");
	Check(Is_Valid_Kind(static_cast<uint8_t>(FlareKind::EMERGENCY)), "EMERGENCY valid");
	Check(Is_Valid_Kind(static_cast<uint8_t>(FlareKind::LANDING)), "LANDING valid");
	Check(!Is_Valid_Kind(4), "out-of-range kind rejected");

	Check(Parse_Kind_Name("IllumFlare") == FlareKind::ILLUMINATION, "Parse IllumFlare");
	Check(Parse_Kind_Name("lighting") == FlareKind::ILLUMINATION, "Parse lighting case-insensitive");
	Check(Parse_Kind_Name("EmergencyFlare") == FlareKind::EMERGENCY, "Parse EmergencyFlare");
	Check(Parse_Kind_Name("distress") == FlareKind::EMERGENCY, "Parse distress");
	Check(Parse_Kind_Name("LandingFlare") == FlareKind::LANDING, "Parse LandingFlare");
	Check(Parse_Kind_Name("LZ") == FlareKind::LANDING, "Parse LZ");
	Check(Parse_Kind_Name("Unknown") == FlareKind::NONE, "Parse unknown -> NONE");
	Check(Parse_Kind_Name(nullptr) == FlareKind::NONE, "Parse nullptr -> NONE");

	Check(Is_Visible_To_Enemies(FlareKind::ILLUMINATION), "Illumination flare visible to enemies");
	Check(Is_Visible_To_Enemies(FlareKind::EMERGENCY), "Emergency flare visible to enemies");
	Check(Is_Visible_To_Enemies(FlareKind::LANDING), "Landing flare visible to enemies");
	Check(!Is_Visible_To_Enemies(FlareKind::NONE), "NONE not visible");
}

void Test_Descent_And_Night_Relief(void)
{
	using namespace FlareLogic;
	int const dur = Burn_Duration_Frames(FlareKind::ILLUMINATION);
	Check(dur == 375, "Illumination burns 375 frames (25s)");
	Check(Illum_Height_Leptons(0, dur) == ILLUM_START_Z, "Illum starts at ILLUM_START_Z");
	Check(Illum_Height_Leptons(dur, dur) == ILLUM_END_Z, "Illum ends at ILLUM_END_Z");
	int const mid = Illum_Height_Leptons(dur / 2, dur);
	Check(mid < ILLUM_START_Z && mid > ILLUM_END_Z, "Illum mid-descent between start and end");
	Check(Illum_Height_Leptons(100, dur) > Illum_Height_Leptons(200, dur), "Illum descends monotonically");

	int const center_boost = Light_Boost_At(FlareKind::ILLUMINATION, 10, dur, 0);
	int const half_boost = Light_Boost_At(FlareKind::ILLUMINATION, 10, dur, Light_Relief_Radius_Leptons(FlareKind::ILLUMINATION) / 2);
	int const edge_boost = Light_Boost_At(FlareKind::ILLUMINATION, 10, dur, Light_Relief_Radius_Leptons(FlareKind::ILLUMINATION));
	Check(center_boost == 1024, "Illum center gives full 1024 night relief");
	Check(half_boost > 450 && half_boost < 560, "Illum half-radius gives ~50% relief");
	Check(edge_boost == 0, "Illum outside radius gives 0 relief");
	Check(Light_Boost_At(FlareKind::ILLUMINATION, dur, dur, 0) == 0, "Expired flare gives 0 relief");
	Check(Light_Boost_At(FlareKind::ILLUMINATION, dur - 5, dur, 0) < center_boost, "Tail fade reduces boost near burnout");

	int const emerg_boost = Light_Boost_At(FlareKind::EMERGENCY, 10, Burn_Duration_Frames(FlareKind::EMERGENCY), 0);
	int const land_boost = Light_Boost_At(FlareKind::LANDING, 10, Burn_Duration_Frames(FlareKind::LANDING), 0);
	Check(emerg_boost == Peak_Light_Boost(FlareKind::EMERGENCY), "Emergency peak matches table");
	Check(land_boost == Peak_Light_Boost(FlareKind::LANDING), "Landing peak matches table");
}

void Test_Optics_And_Classification(void)
{
	using namespace FlareLogic;
	Check(Team_Beacon_Is_Urgent(3), "Need help glyph (3) is urgent");
	Check(Team_Beacon_Is_Urgent(7), "Danger glyph (7) is urgent");
	Check(!Team_Beacon_Is_Urgent(0), "Attack glyph (0) is normal");
	Check(!Team_Beacon_Is_Urgent(-1), "Plain beacon (-1) is normal");

	Check(Is_Ambient_Emergency_Crash_Asset("CACRSH01", "CACRSH01"), "CACRSH01 is crash site");
	Check(Is_Ambient_Emergency_Crash_Asset("GAKODK", "GAKODK"), "GAKODK is crash site");
	Check(Is_Ambient_Emergency_Crash_Asset("C_KODIAK", "C_KODIAK"), "C_KODIAK is crash site");
	Check(!Is_Ambient_Emergency_Crash_Asset("GACNST", "GACNST"), "GACNST is not crash site");

	Check(Is_Emergency_Strobe_Structure("GACNST"), "GACNST supports emergency strobe");
	Check(Is_Emergency_Strobe_Structure("NAWEAP"), "NAWEAP supports emergency strobe");
	Check(!Is_Emergency_Strobe_Structure("GAWALL"), "GAWALL does not support emergency strobe");

	float const peak_full = Beacon_Strobe_Envelope(0.10, false);
	float const peak_red = Beacon_Strobe_Envelope(0.10, true);
	Check(peak_full > 0.85f && peak_full <= 1.0f, "BEACON strobe reaches bright peak");
	Check(peak_red <= 0.71f && peak_red >= 0.20f, "Reduced flashes caps BEACON strobe peak");

	float const flick_full = Emergency_Flicker(42u, 1.25, false);
	float const flick_red = Emergency_Flicker(42u, 1.25, true);
	Check(flick_full >= 0.45f && flick_full <= 1.0f, "Emergency flicker bounded");
	Check(flick_red >= 0.55f && flick_red <= 0.90f, "Reduced emergency flicker gentle");

	float const lz_s = Landing_Strobe_Envelope(0.07, false);
	Check(lz_s > 0.70f && lz_s <= 1.0f, "Landing strobe peaks cleanly");

	float const tb_u = Team_Beacon_Crown_Pulse(123, true, false);
	float const tb_n = Team_Beacon_Crown_Pulse(123, false, false);
	Check(tb_u > 0.80f && tb_n > 0.40f, "Team beacon crown pulses cleanly");
}

bool Near(FlareLogic::FlareRgb const & c, float r, float g, float b)
{
	return std::fabs(c.R - r) < 0.005f && std::fabs(c.G - g) < 0.005f && std::fabs(c.B - b) < 0.005f;
}

void Test_House_Tint(void)
{
	using namespace FlareLogic;
	Check(Near(House_Flare_Color(255, 0, 0), 1.0f, 0.0f, 0.0f), "Bright house color is kept as it is");
	Check(Near(House_Flare_Color(0, 0, 51), 0.0f, 0.0f, 0.70f), "Dark house color is lifted in its own hue");
	Check(Near(House_Flare_Color(100, 50, 0), 0.70f, 0.35f, 0.0f), "Lifting keeps the channel proportions");
	Check(Near(House_Flare_Color(0, 0, 0), 0.70f, 0.70f, 0.70f), "Black house color burns neutral");

	FlareTint tint;
	Check(Near(tint.Or(1.0f, 0.14f, 0.10f, 0.5f), 1.0f, 0.14f, 0.10f), "Without a house the stock color stands");
	tint.IsHouse = true;
	tint.Color = FlareRgb{0.0f, 0.0f, 1.0f};
	Check(Near(tint.Or(1.0f, 0.14f, 0.10f), 0.0f, 0.0f, 1.0f), "House color replaces the stock color");
	Check(Near(tint.Or(1.0f, 0.14f, 0.10f, 0.5f), 0.5f, 0.5f, 1.0f), "White share mixes into the house color");
}

void Test_Team_Beacon_Art_Integrity(void)
{
	TeamBeaconArt::Sprite const & s1 = TeamBeaconArt::For_Scale(1);
	TeamBeaconArt::Sprite const & s2 = TeamBeaconArt::For_Scale(2);
	Check(s1.Width == 24 && s1.Height == 34, "1x team beacon sprite is 24x34");
	Check(s2.Width == 48 && s2.Height == 68, "2x team beacon sprite is 48x68");
	Check(s1.AnchorX > 0 && s1.AnchorX < s1.Width && s1.AnchorY > 0 && s1.AnchorY < s1.Height, "1x anchor inside sprite");
	Check(s2.AnchorX > 0 && s2.AnchorX < s2.Width && s2.AnchorY > 0 && s2.AnchorY < s2.Height, "2x anchor inside sprite");

	int opaque1 = 0, accent1 = 0;
	for (int i = 0; i < s1.Width * s1.Height; i++) {
		if (s1.Pixels[i * 5 + 3] > 20) opaque1++;
		if (s1.Pixels[i * 5 + 4] > 80) accent1++;
	}
	int opaque2 = 0, accent2 = 0;
	for (int i = 0; i < s2.Width * s2.Height; i++) {
		if (s2.Pixels[i * 5 + 3] > 20) opaque2++;
		if (s2.Pixels[i * 5 + 4] > 80) accent2++;
	}
	Check(opaque1 > 40 && accent1 > 4, "1x team beacon has solid body and house-tinted dome pixels");
	Check(opaque2 > 160 && accent2 > 16, "2x team beacon has solid body and house-tinted dome pixels");
}

} // namespace

int main(void)
{
	Test_Kinds_And_Parsing();
	Test_Descent_And_Night_Relief();
	Test_Optics_And_Classification();
	Test_House_Tint();
	Test_Team_Beacon_Art_Integrity();
	if (g_failed == 0) {
		std::printf("flarelogic: all checks passed\n");
		return 0;
	}
	std::fprintf(stderr, "flarelogic: %d failure(s)\n", g_failed);
	return 1;
}
