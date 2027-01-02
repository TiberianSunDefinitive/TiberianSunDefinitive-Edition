/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Data-contract unit test for Wave-1 Tokyo rail optics, audio, and INI parity:
//  - Always checks engine headers (meshvehicle.h, headlightlook.h, terrainlight.h, trafficsignal.h)
//  - When the Wave-1 staged data folder is provided (OPENTS_RAIL_STAGE_DIR),
//    validates staged SPATIAL.INI, YRPARITY.INI, TOKYO.INI, and 9 IMA-ADPCM Tokyo rail WAVs;
//    skips staged-file assertions gracefully in CI when the scratch directory is absent.

#include "headlightlook.h"
#include "meshvehicle.h"
#include "terrainlight.h"
#include "trafficsignal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int Assertions = 0;
int Failures = 0;


void Check(bool condition, char const * what)
{
	Assertions++;
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Check_Fmt(bool condition, std::string const & what)
{
	Check(condition, what.c_str());
}


std::string Trim(std::string const & s)
{
	size_t const a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return {};
	size_t const b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}


std::string Strip_Comment(std::string const & s)
{
	size_t const semi = s.find(';');
	return Trim(semi == std::string::npos ? s : s.substr(0, semi));
}


std::string Upper(std::string s)
{
	for (char & c : s) {
		c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	}
	return s;
}


struct IniData {
	// Section (uppercase) -> list of (key_upper, value_trimmed_no_comment)
	std::map<std::string, std::vector<std::pair<std::string, std::string>>> Sections;

	bool Has_Section(std::string const & name) const
	{
		return Sections.find(Upper(name)) != Sections.end();
	}

	std::string Get(std::string const & section, std::string const & key) const
	{
		auto it = Sections.find(Upper(section));
		if (it == Sections.end()) return {};
		std::string const ku = Upper(key);
		std::string out;
		for (auto const & kv : it->second) {
			if (kv.first == ku) {
				out = kv.second;
			}
		}
		return out;
	}
};


bool Load_Ini(std::filesystem::path const & path, IniData & out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f.is_open()) return false;
	std::string cur;
	std::string line;
	while (std::getline(f, line)) {
		std::string const s = Strip_Comment(line);
		if (s.empty()) continue;
		if (s.front() == '[' && s.back() == ']') {
			cur = Upper(Trim(s.substr(1, s.size() - 2)));
			out.Sections[cur];
			continue;
		}
		if (cur.empty()) continue;
		size_t const eq = s.find('=');
		if (eq == std::string::npos) continue;
		std::string const k = Upper(Trim(s.substr(0, eq)));
		std::string const v = Trim(s.substr(eq + 1));
		out.Sections[cur].emplace_back(k, v);
	}
	return true;
}


std::vector<std::string> Split_Comma(std::string const & s)
{
	std::vector<std::string> parts;
	size_t start = 0;
	for (;;) {
		size_t const pos = s.find(',', start);
		if (pos == std::string::npos) {
			parts.push_back(Trim(s.substr(start)));
			break;
		}
		parts.push_back(Trim(s.substr(start, pos - start)));
		start = pos + 1;
	}
	return parts;
}


bool Verify_Ima_Adpcm_Wav(std::filesystem::path const & path)
{
	std::ifstream f(path, std::ios::binary);
	if (!f.is_open()) return false;
	std::vector<std::uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (buf.size() < 60) return false;
	if (std::memcmp(buf.data(), "RIFF", 4) != 0 || std::memcmp(buf.data() + 8, "WAVE", 4) != 0) return false;

	auto u16 = [&](size_t off) -> std::uint16_t {
		return static_cast<std::uint16_t>(buf[off] | (static_cast<std::uint16_t>(buf[off + 1]) << 8));
	};
	auto u32 = [&](size_t off) -> std::uint32_t {
		return static_cast<std::uint32_t>(buf[off])
			| (static_cast<std::uint32_t>(buf[off + 1]) << 8)
			| (static_cast<std::uint32_t>(buf[off + 2]) << 16)
			| (static_cast<std::uint32_t>(buf[off + 3]) << 24);
	};

	bool fmt_ok = false;
	bool data_ok = false;
	size_t pos = 12;
	while (pos + 8 <= buf.size()) {
		std::uint32_t const csz = u32(pos + 4);
		if (pos + 8 + csz > buf.size()) break;
		if (std::memcmp(buf.data() + pos, "fmt ", 4) == 0 && csz >= 20) {
			std::uint16_t const tag = u16(pos + 8);
			std::uint16_t const ch = u16(pos + 10);
			std::uint32_t const rate = u32(pos + 12);
			std::uint16_t const align = u16(pos + 20);
			std::uint16_t const bits = u16(pos + 22);
			std::uint16_t const cb = u16(pos + 24);
			std::uint16_t const spb = u16(pos + 26);
			fmt_ok = (tag == 17 && ch == 1 && rate == 22050 && align == 1024 && bits == 4 && cb == 2 && spb == 2041);
		} else if (std::memcmp(buf.data() + pos, "data", 4) == 0) {
			data_ok = (csz > 0 && (csz % 1024u) == 0u);
		}
		pos += 8 + csz + (csz & 1u);
	}
	return fmt_ok && data_ok;
}


constexpr char const * ALL_TOKYO_TRAINS[16] = {
	"TKSHNK", "TKCOMM", "TKPASS", "TKDOUB", "TKCONT", "TKTANK", "TKARMD", "TKMAINT",
	"JPEMU1", "JPEMU2", "JPLOC1", "JPEXP1", "JPEXP2", "JPFRTL", "JPFRTC", "JPFRTT"
};

constexpr char const * LEAD_TOKYO_TRAINS[7] = {
	"TKSHNK", "TKCOMM", "TKMAINT", "JPEMU1", "JPLOC1", "JPEXP1", "JPFRTL"
};

constexpr char const * TOWED_TOKYO_TRAINS[9] = {
	"TKPASS", "TKDOUB", "TKCONT", "TKTANK", "TKARMD", "JPEMU2", "JPEXP2", "JPFRTC", "JPFRTT"
};


void Test_Engine_Header_Contracts(void)
{
	// 1. All 16 TK*/JP* trains must exist in GpuMeshPose::LAMP_PLACES.
	for (char const * name : ALL_TOKYO_TRAINS) {
		GpuMeshPose::LampPlace const * lp = GpuMeshPose::Find_Lamps(name);
		Check_Fmt(lp != nullptr, std::string("meshvehicle.h LAMP_PLACES contains ") + name);
	}

	// Lead cabs carry both forward head lamps and rear tail lamps.
	for (char const * name : LEAD_TOKYO_TRAINS) {
		GpuMeshPose::LampPlace const * lp = GpuMeshPose::Find_Lamps(name);
		bool const ok = (lp != nullptr)
			&& lp->Head.X > 20.0f && lp->Head.Y > 2.0f && lp->Head.Z > 3.0f
			&& lp->Tail.X < -20.0f && lp->Tail.Y > 2.0f && lp->Tail.Z > 3.0f;
		Check_Fmt(ok, std::string("meshvehicle.h lead cab ") + name + " has valid head and tail spots");
	}

	// Towed coaches and freight wagons carry rear tail lamps only (no forward headlights).
	for (char const * name : TOWED_TOKYO_TRAINS) {
		GpuMeshPose::LampPlace const * lp = GpuMeshPose::Find_Lamps(name);
		bool const ok = (lp != nullptr)
			&& lp->Head.X == 0.0f && lp->Head.Z == 0.0f
			&& lp->Tail.X < -20.0f && lp->Tail.Y > 2.0f && lp->Tail.Z > 3.0f;
		Check_Fmt(ok, std::string("meshvehicle.h towed car ") + name + " has tail lamp spot only");
	}

	// Verify exact JPEMU1 head/tail coordinates.
	if (GpuMeshPose::LampPlace const * emu = GpuMeshPose::Find_Lamps("JPEMU1")) {
		bool const exact = std::fabs(emu->Head.X - 25.8f) < 0.01f
			&& std::fabs(emu->Head.Y - 4.5f) < 0.01f
			&& std::fabs(emu->Head.Z - 8.86f) < 0.01f
			&& std::fabs(emu->Tail.X - (-25.4f)) < 0.01f
			&& std::fabs(emu->Tail.Y - 4.3f) < 0.01f
			&& std::fabs(emu->Tail.Z - 4.74f) < 0.01f;
		Check(exact, "JPEMU1 head/tail spots match plan geometry");
	}

	// 2. HeadlightLook optics: modern LED rail cabs vs warm-filament regional/freight locomotives.
	for (char const * led_cab : { "TKSHNK", "TKCOMM", "TKMAINT", "JPEMU1", "JPEXP1" }) {
		HeadlightLook::HeadlightProfile const p = HeadlightLook::Classify_Unit(led_cab, false, false, false, false, true, false);
		Check_Fmt(p.Archetype == HeadlightLook::BeamArchetype::HeavyArmor && p.Tight && !p.WarmFilament && p.B >= 0.99f,
			std::string("headlightlook.h classifies ") + led_cab + " as cool-white LED rail beam");
	}
	for (char const * warm_cab : { "JPLOC1", "JPFRTL" }) {
		HeadlightLook::HeadlightProfile const p = HeadlightLook::Classify_Unit(warm_cab, false, false, false, false, true, false);
		Check_Fmt(p.Archetype == HeadlightLook::BeamArchetype::HeavyArmor && p.Tight && p.WarmFilament,
			std::string("headlightlook.h keeps ") + warm_cab + " as warm-filament rail beam");
	}

	// 3. TerrainLight::Lamp_Arm: TKYLMP01..12 overhead arms, TKYLMP13..14 non-directional bollards, TKYLAMP01..16 compat.
	int ax = 0, ay = 0;
	Check(TerrainLight::Lamp_Arm("TKYLMP01", ax, ay) && ax == 1 && ay == 0
		&& TerrainLight::Lamp_Arm("TKYLMP12", ax, ay) && ax == 0 && ay == 1,
		"terrainlight.h TKYLMP01..12 have overhead directional arms");
	Check(!TerrainLight::Lamp_Arm("TKYLMP13", ax, ay) && !TerrainLight::Lamp_Arm("TKYLMP14", ax, ay),
		"terrainlight.h TKYLMP13..14 bollards have no overhead arm");
	Check(TerrainLight::Lamp_Arm("TKYLAMP01", ax, ay) && TerrainLight::Lamp_Arm("TKYLAMP16", ax, ay)
		&& !TerrainLight::Lamp_Arm("TKYLAMP17", ax, ay),
		"terrainlight.h keeps TKYLAMP01..16 compatibility");

	// 4. TrafficSignal active mode parsing for pedestrian and grade crossing modes.
	Check(TrafficSignal::Parse_Mode("bc_ped_ew") == TrafficSignal::Mode::BC_PED_EW
		&& TrafficSignal::Parse_Mode("bc_ped_ns") == TrafficSignal::Mode::BC_PED_NS
		&& TrafficSignal::Parse_Mode("rail_gate") == TrafficSignal::Mode::RAIL_GATE
		&& TrafficSignal::Is_Active_Mode(TrafficSignal::Mode::BC_PED_EW)
		&& TrafficSignal::Is_Active_Mode(TrafficSignal::Mode::BC_PED_NS)
		&& TrafficSignal::Is_Active_Mode(TrafficSignal::Mode::RAIL_GATE),
		"trafficsignal.h parses bc_ped_ew, bc_ped_ns, and rail_gate as active modes");
}


std::filesystem::path Find_Stage_Dir(void)
{
	if (char const * env = std::getenv("OPENTS_RAIL_STAGE_DIR")) {
		if (*env != '\0') {
			return std::filesystem::path(env);
		}
	}
	return std::filesystem::path{};
}


void Test_Staged_Data_Contracts(void)
{
	std::filesystem::path const stage = Find_Stage_Dir();
	if (stage.empty()) {
		std::printf("SKIPPED staged rail-data checks (OPENTS_RAIL_STAGE_DIR not set)\n");
		return;
	}
	std::filesystem::path const ini_dir = stage / "ini";
	if (!std::filesystem::is_directory(ini_dir)) {
		std::printf("SKIPPED staged rail-data checks (stage path absent: %s)\n", stage.string().c_str());
		return;
	}

	// --- Staged SPATIAL.INI & 9 IMA-ADPCM Tokyo Rail WAVs ---
	IniData spatial;
	Check(Load_Ini(ini_dir / "SPATIAL.INI", spatial), "loads staged SPATIAL.INI");
	std::filesystem::path const amb_dir = stage / "game-src" / "EXPAND98" / "Ambient";

	std::set<std::string> listed_profiles;
	if (auto it = spatial.Sections.find("PROFILES"); it != spatial.Sections.end()) {
		for (auto const & kv : it->second) {
			listed_profiles.insert(Upper(kv.second));
		}
	}

	for (char const * dead : { "TOKYORAILHUM", "TOKYOMAGLEVPASS", "TOKYOCROSSINGBELL" }) {
		Check_Fmt(listed_profiles.count(dead) == 0 && !spatial.Has_Section(dead),
			std::string("staged SPATIAL.INI removes dead placeholder ") + dead);
	}

	for (char const * train : ALL_TOKYO_TRAINS) {
		std::string const binding = spatial.Get("Units", train);
		std::vector<std::string> const cols = Split_Comma(binding);
		bool ok = !cols.empty() && !cols[0].empty();
		for (size_t i = 0; i < std::min<size_t>(cols.size(), 3u); ++i) {
			if (cols[i].empty()) continue;
			std::string const pu = Upper(cols[i]);
			if (listed_profiles.count(pu) == 0 || !spatial.Has_Section(pu)) {
				ok = false;
				break;
			}
			std::string const sample = spatial.Get(pu, "Sample");
			if (sample.empty() || !std::filesystem::is_regular_file(amb_dir / (sample + ".wav"))) {
				ok = false;
				break;
			}
		}
		Check_Fmt(ok, std::string("staged SPATIAL.INI wires ") + train + " to valid Tky_* profiles and staged WAVs");
	}

	constexpr char const * EXPECTED_WAVS[9] = {
		"tky_maglev_loop.wav", "tky_maglev_start.wav", "tky_maglev_stop.wav",
		"tky_vvvf_loop.wav", "tky_vvvf_start.wav", "tky_freight_loop.wav",
		"tky_fumikiri_bell.wav", "tky_train_horn_elec.wav", "tky_station_chime.wav"
	};
	for (char const * wav : EXPECTED_WAVS) {
		Check_Fmt(Verify_Ima_Adpcm_Wav(amb_dir / wav),
			std::string("staged WAV is 4-bit IMA-ADPCM 22050 Hz mono: ") + wav);
	}

	// --- Staged YRPARITY.INI ---
	IniData yr;
	Check(Load_Ini(ini_dir / "YRPARITY.INI", yr), "loads staged YRPARITY.INI");

	for (char const * gantry : { "TKPGH1", "TKPGH2", "TKPGM1", "TKPGM2" }) {
		std::string const tem = yr.Get(gantry, "TemperateOccupationBits");
		std::string const sno = yr.Get(gantry, "SnowOccupationBits");
		Check_Fmt(tem == "0" && sno == "0",
			std::string("staged YRPARITY.INI sets OccupationBits=0 on portal gantry ") + gantry);
	}

	for (char const * erail : { "ERAILH", "ERAILM", "ERAILR" }) {
		std::string const lt = Upper(yr.Get(erail, "LegalTarget"));
		Check_Fmt(lt == "NO" || lt == "FALSE",
			std::string("staged YRPARITY.INI sets LegalTarget=no on ") + erail);
	}

	for (char const * freight : { "JPFRTC", "JPFRTT", "TKCONT", "TKTANK" }) {
		std::string const cc = Upper(yr.Get(freight, "CarriesCrate"));
		Check_Fmt(cc == "YES" || cc == "TRUE",
			std::string("staged YRPARITY.INI sets CarriesCrate=yes on ") + freight);
	}

	Check(yr.Get("TKARMD", "ThreatPosed") == "0", "staged YRPARITY.INI sets ThreatPosed=0 on TKARMD");
	{
		std::string const cpa = Upper(yr.Get("TKARMD", "CanPassiveAcquire"));
		std::string const naf = Upper(yr.Get("TKARMD", "NoAutoFire"));
		Check((cpa == "NO" || cpa == "FALSE") && (naf == "YES" || naf == "TRUE"),
			"staged YRPARITY.INI sets CanPassiveAcquire=no and NoAutoFire=yes on TKARMD");
	}

	// JPRC05 / JPRC05B snow & temperate occupation bits both 0.
	for (char const * sig : { "JPRC05", "JPRC05B" }) {
		Check_Fmt(yr.Get(sig, "TemperateOccupationBits") == "0" && yr.Get(sig, "SnowOccupationBits") == "0",
			std::string("staged YRPARITY.INI sets TemperateOccupationBits=0 and SnowOccupationBits=0 on ") + sig);
	}

	// JPSB61..62R disable permanent static red night glow (ShaderFX::Rail_Lights drives active crossing flash).
	for (char const * jpsb : { "JPSB61", "JPSB61R", "JPSB62", "JPSB62R" }) {
		std::string const lit = Upper(yr.Get(jpsb, "IsLightEnabled"));
		Check_Fmt(lit == "NO" || lit == "FALSE",
			std::string("staged YRPARITY.INI disables idle red glow (IsLightEnabled=no) on ") + jpsb);
	}

	// Ambient Tokyo/JR rail & civilian road traffic units set Insignificant=yes so CurUnits/UnitTotals stay clean.
	for (char const * train : ALL_TOKYO_TRAINS) {
		std::string const insig = Upper(yr.Get(train, "Insignificant"));
		Check_Fmt(insig == "YES" || insig == "TRUE",
			std::string("staged YRPARITY.INI sets Insignificant=yes on rail traffic unit ") + train);
	}
	constexpr char const * ALL_TOKYO_ROAD_UNITS[18] = {
		"TKKBOX", "TKKOBV", "TKKTR", "TKSHOB", "TKKEI", "TKTAXI", "TKDELV", "TKCLNR",
		"TKMAIV", "TKSHTL", "TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS", "TKAMBU",
		"TKRIOT"
	};
	for (char const * road_u : ALL_TOKYO_ROAD_UNITS) {
		std::string const insig = Upper(yr.Get(road_u, "Insignificant"));
		Check_Fmt(insig == "YES" || insig == "TRUE",
			std::string("staged YRPARITY.INI sets Insignificant=yes on ambient civilian/responder unit ") + road_u);
	}

	// Harmonized family speeds: express (9) > commuter (8) > freight/regional/maint (7).
	auto speed_of = [&](char const * nm) -> int {
		std::string const s = yr.Get(nm, "Speed");
		return s.empty() ? -1 : std::atoi(s.c_str());
	};
	int const spd_exp = speed_of("TKSHNK");
	int const spd_com = speed_of("TKCOMM");
	int const spd_frt = speed_of("JPFRTL");
	Check(spd_exp > spd_com && spd_com > spd_frt && spd_frt > 0,
		"staged YRPARITY.INI preserves express > commuter > freight speed hierarchy");
	Check(speed_of("TKDOUB") == spd_exp && speed_of("JPEXP1") == spd_exp && speed_of("JPEXP2") == spd_exp,
		"staged YRPARITY.INI harmonizes express consist speeds");
	Check(speed_of("TKPASS") == spd_com && speed_of("JPEMU1") == spd_com && speed_of("JPEMU2") == spd_com,
		"staged YRPARITY.INI harmonizes commuter consist speeds");
	Check(speed_of("TKCONT") == spd_frt && speed_of("TKTANK") == spd_frt && speed_of("TKARMD") == spd_frt
		&& speed_of("TKMAINT") == spd_frt && speed_of("JPFRTC") == spd_frt && speed_of("JPFRTT") == spd_frt
		&& speed_of("JPLOC1") == spd_frt,
		"staged YRPARITY.INI harmonizes freight/regional/maintenance consist speeds");

	// Zero BuildupFilename on Neutral TK*/JP* rail buildings.
	bool any_buildup = false;
	for (auto const & sec : yr.Sections) {
		std::string const & nm = sec.first;
		bool const is_rail_bldg = (nm.rfind("TKSTN", 0) == 0 || nm.rfind("TKTERM", 0) == 0 || nm.rfind("TKDEPO", 0) == 0
			|| nm.rfind("TKSIGT", 0) == 0 || nm.rfind("TKTRAC", 0) == 0 || nm.rfind("TKFRGT", 0) == 0
			|| nm.rfind("TKGATE", 0) == 0 || nm.rfind("TKCONC", 0) == 0 || nm.rfind("JPSTN", 0) == 0
			|| nm.rfind("JPDEPO", 0) == 0 || nm.rfind("JPFRGT", 0) == 0 || nm.rfind("JPGATE", 0) == 0
			|| nm.rfind("JPSIGT", 0) == 0 || nm.rfind("JPTRAC", 0) == 0);
		if (!is_rail_bldg) continue;
		if (!yr.Get(nm, "BuildupFilename").empty()) {
			any_buildup = true;
		}
	}
	Check(!any_buildup, "staged YRPARITY.INI has zero BuildupFilename on Neutral TK*/JP* rail buildings");

	// Signal wiring: JPRC05/05B (rail_block), TKYPED01..04 (bc_ped_ew/ns + IsLightEnabled), TKYXNG01..04 (rail_gate).
	for (char const * sig : { "JPRC05", "JPRC05B" }) {
		Check_Fmt(Upper(yr.Get(sig, "TrafficSignal")) == "RAIL_BLOCK",
			std::string("staged YRPARITY.INI sets TrafficSignal=rail_block on ") + sig);
	}
	struct PedExpect { char const * Name; char const * Mode; TrafficSignal::Mode Parsed; };
	for (PedExpect const & pe : {
		PedExpect{ "TKYPED01", "BC_PED_EW", TrafficSignal::Mode::BC_PED_EW },
		PedExpect{ "TKYPED02", "BC_PED_NS", TrafficSignal::Mode::BC_PED_NS },
		PedExpect{ "TKYPED03", "BC_PED_EW", TrafficSignal::Mode::BC_PED_EW },
		PedExpect{ "TKYPED04", "BC_PED_NS", TrafficSignal::Mode::BC_PED_NS },
	}) {
		std::string const raw_mode = yr.Get(pe.Name, "TrafficSignal");
		std::string const lit = Upper(yr.Get(pe.Name, "IsLightEnabled"));
		Check_Fmt(Upper(raw_mode) == pe.Mode
			&& TrafficSignal::Parse_Mode(raw_mode.c_str()) == pe.Parsed
			&& (lit == "YES" || lit == "TRUE"),
			std::string("staged YRPARITY.INI wires ") + pe.Name + " to " + pe.Mode + " with IsLightEnabled=yes");
	}
	for (char const * xng : { "TKYXNG01", "TKYXNG02", "TKYXNG03", "TKYXNG04" }) {
		std::string const raw_mode = yr.Get(xng, "TrafficSignal");
		Check_Fmt(TrafficSignal::Parse_Mode(raw_mode.c_str()) == TrafficSignal::Mode::RAIL_GATE,
			std::string("staged YRPARITY.INI keeps TrafficSignal=rail_gate on ") + xng);
	}
	// Legacy TKYSIG01..12 IDs 1574..1585 stay registered in [TerrainTypes] for Game.map compatibility.
	bool tkysig_ids_ok = true;
	for (int i = 1; i <= 12; ++i) {
		char key[16], val[16];
		std::snprintf(key, sizeof(key), "%d", 1573 + i);
		std::snprintf(val, sizeof(val), "TKYSIG%02d", i);
		if (Upper(yr.Get("TerrainTypes", key)) != val) {
			tkysig_ids_ok = false;
		}
	}
	Check(tkysig_ids_ok, "staged YRPARITY.INI preserves TerrainTypes 1574..1585 (TKYSIG01..12)");

	// --- Staged TOKYO.INI ---
	IniData tokyo;
	Check(Load_Ini(ini_dir / "TOKYO.INI", tokyo), "loads staged TOKYO.INI");

	struct RoofExpect { char const * Section; char const * A03; char const * A04; };
	for (RoofExpect const & r : {
		RoofExpect{ "Lit Road Tunnel",   "PTOPA03", "PTOPA04" },
		RoofExpect{ "Rock Road Tunnel",  "PTOPB03", "PTOPB04" },
		RoofExpect{ "Stone Rail Tunnel", "PTOPC03", "PTOPC04" },
		RoofExpect{ "Lit Rail Tunnel",   "PTOPD03", "PTOPD04" },
	}) {
		bool const ok = tokyo.Has_Section(r.Section)
			&& Upper(tokyo.Get(r.Section, "Tile03Anim")) == r.A03
			&& tokyo.Get(r.Section, "Tile03XOffset") == "24"
			&& tokyo.Get(r.Section, "Tile03YOffset") == "-25"
			&& tokyo.Get(r.Section, "Tile03AttachesTo") == "3"
			&& tokyo.Get(r.Section, "Tile03ZAdjust") == "-100"
			&& Upper(tokyo.Get(r.Section, "Tile04Anim")) == r.A04
			&& tokyo.Get(r.Section, "Tile04XOffset") == "-24"
			&& tokyo.Get(r.Section, "Tile04YOffset") == "-25"
			&& tokyo.Get(r.Section, "Tile04AttachesTo") == "1"
			&& tokyo.Get(r.Section, "Tile04ZAdjust") == "-100";
		Check_Fmt(ok, std::string("staged TOKYO.INI defines tunnel roof section [") + r.Section + "]");
	}

	bool any_tkysig_roadside = false;
	if (auto it = tokyo.Sections.find("ROADSIDE"); it != tokyo.Sections.end()) {
		for (auto const & kv : it->second) {
			std::string const vu = Upper(kv.second);
			if (vu.rfind("TKYSIG0", 0) == 0 || vu.rfind("TKYSIG1", 0) == 0) {
				any_tkysig_roadside = true;
			}
		}
	}
	Check(!any_tkysig_roadside, "staged TOKYO.INI removes legacy static TKYSIG01..12 from [Roadside]");
}

}	// namespace


int main()
{
	Test_Engine_Header_Contracts();
	Test_Staged_Data_Contracts();
	std::printf("\n%d assertions, %d failed\n", Assertions, Failures);
	return Failures == 0 ? 0 : 1;
}
