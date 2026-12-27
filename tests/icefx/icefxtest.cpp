#include "icefxmath.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int failures = 0;

void Check(bool ok, char const * label)
{
	if (!ok) {
		std::printf("FAIL: %s\n", label);
		failures++;
	}
}

std::string Read_File(std::string const & path)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		return {};
	}
	std::ostringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

std::string Slice_Between(std::string const & src, char const * start_marker, char const * end_marker)
{
	size_t const a = src.find(start_marker);
	if (a == std::string::npos) {
		return {};
	}
	size_t const b = (end_marker != nullptr) ? src.find(end_marker, a + std::strlen(start_marker)) : std::string::npos;
	if (b == std::string::npos) {
		return src.substr(a);
	}
	return src.substr(a, b - a);
}

}

int main()
{
	using namespace IceFXMath;

	// Tile classification across all three snow ice sets (Ice1Set, Ice2Set, Ice3Set).
	constexpr int ICE1 = 310;
	constexpr int ICE2 = 374;
	constexpr int ICE3 = 438;
	constexpr int CRACKED = 16;
	constexpr int EDGE = 17;
	constexpr int COUNT = 64;

	Check(Classify_Tile(false, ICE1, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::None, "non-snow theater classifies as None");
	Check(Classify_Tile(true, ICE1 + 0, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Intact, "Ice1Set[0] is Intact");
	Check(Classify_Tile(true, ICE1 + 15, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Intact, "Ice1Set[15] is Intact");
	Check(Classify_Tile(true, ICE1 + 16, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Cracked, "Ice1Set[16] is Cracked");
	Check(Classify_Tile(true, ICE1 + 17, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Edge, "Ice1Set[17] is Edge");
	Check(Classify_Tile(true, ICE2 + 16, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Cracked, "Ice2Set[16] is Cracked");
	Check(Classify_Tile(true, ICE3 + 0, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Intact, "Ice3Set[0] is Intact");
	Check(Classify_Tile(true, ICE3 + 16, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Cracked, "Ice3Set[16] is Cracked");
	Check(Classify_Tile(true, ICE3 + 63, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::Edge, "Ice3Set[63] is Edge");
	Check(Classify_Tile(true, ICE3 + 64, ICE1, ICE2, ICE3, CRACKED, EDGE, COUNT) == TileKind::None, "past Ice3Set is None");
	Check(Classify_Tile(true, ICE3 + 0, ICE1, ICE2, -1, CRACKED, EDGE, COUNT) == TileKind::None, "invalid Ice3Set (-1) is skipped");

	// Hover risk evaluation.
	SelectionProfile empty;
	Check(Evaluate_Hover_Risk(TileKind::Intact, false, empty) == HoverRisk::SafeIce, "empty selection over intact ice -> SafeIce");
	Check(Evaluate_Hover_Risk(TileKind::Cracked, false, empty) == HoverRisk::CrackedNeutral, "empty selection over cracked ice -> CrackedNeutral");
	Check(Evaluate_Hover_Risk(TileKind::Edge, false, empty) == HoverRisk::None, "edge water tile -> None");

	SelectionProfile one_heavy;
	one_heavy.CrackingVehicleCount = 1;
	Check(Evaluate_Hover_Risk(TileKind::Intact, false, one_heavy) == HoverRisk::WillCrack, "single heavy vehicle on intact ice -> WillCrack");
	Check(Evaluate_Hover_Risk(TileKind::Cracked, false, one_heavy) == HoverRisk::WillBreak, "single heavy vehicle on cracked ice -> WillBreak");
	Check(Evaluate_Hover_Risk(TileKind::Cracked, true, one_heavy) == HoverRisk::None, "bridge over cracked ice -> None");

	SelectionProfile column;
	column.CrackingVehicleCount = 3;
	Check(Evaluate_Hover_Risk(TileKind::Intact, false, column) == HoverRisk::ColumnBreak, "2+ heavy vehicles on intact ice -> ColumnBreak");
	Check(Evaluate_Hover_Risk(TileKind::Cracked, false, column) == HoverRisk::WillBreak, "2+ heavy vehicles on cracked ice -> WillBreak");

	SelectionProfile breaker;
	breaker.BreakingVehicleCount = 1;
	Check(Evaluate_Hover_Risk(TileKind::Intact, false, breaker) == HoverRisk::WillBreak, "instant-breaking vehicle on intact ice -> WillBreak");

	SelectionProfile force_fire;
	force_fire.HasIceBreakerWeapon = true;
	force_fire.ForceAttack = true;
	Check(Evaluate_Hover_Risk(TileKind::Intact, false, force_fire) == HoverRisk::WeaponCrack, "Ctrl + wall/fire weapon on intact ice -> WeaponCrack");
	Check(Evaluate_Hover_Risk(TileKind::Cracked, false, force_fire) == HoverRisk::WeaponBreak, "Ctrl + wall/fire weapon on cracked ice -> WeaponBreak");

	SelectionProfile force_rifle;
	force_rifle.HasIceBreakerWeapon = false;
	force_rifle.ForceAttack = true;
	Check(Evaluate_Hover_Risk(TileKind::Intact, false, force_rifle) == HoverRisk::SafeIce, "Ctrl + non-ice-breaking weapon stays SafeIce");

	// Tooltips and cursor tags.
	Check(Tooltip_Text(TileKind::Intact, HoverRisk::SafeIce) != nullptr, "SafeIce has tooltip");
	Check(Cursor_Tag(TileKind::Intact, HoverRisk::SafeIce) == nullptr, "SafeIce has no noisy cursor tag");
	Check(Cursor_Tag(TileKind::Cracked, HoverRisk::CrackedNeutral) == nullptr, "CrackedNeutral has no noisy cursor tag");
	Check(Cursor_Tag(TileKind::Intact, HoverRisk::WillCrack) != nullptr, "WillCrack shows cursor tag");
	Check(Cursor_Tag(TileKind::Intact, HoverRisk::ColumnBreak) != nullptr, "ColumnBreak shows cursor tag");
	Check(Cursor_Tag(TileKind::Cracked, HoverRisk::WillBreak) != nullptr, "WillBreak shows cursor tag");
	Check(Cursor_Tag(TileKind::Cracked, HoverRisk::WeaponBreak) != nullptr, "WeaponBreak shows cursor tag");

	// Mark styles and ReduceFlashes stability.
	MarkVisual const red_lo = Mark_Style(HoverRisk::WillBreak, 0.0f, true);
	MarkVisual const red_hi = Mark_Style(HoverRisk::WillBreak, 1.0f, true);
	Check(red_lo.Cross && red_lo.Red > red_lo.Green && red_lo.FillAlpha == red_hi.FillAlpha, "ReduceFlashes holds WillBreak mark alpha steady");

	// Break cell deduplication (1x1 weapon break vs 2x2 vehicle break).
	CellXY const weapon_raw[4] = { {10, 20}, {10, 20}, {10, 20}, {10, 20} };
	CellXY unique_out[4] = {};
	Check(Unique_Break_Cells(weapon_raw, 4, unique_out, 4) == 1, "weapon break deduplicates 4 identical cells to 1");
	CellXY const veh_raw[4] = { {10, 20}, {11, 20}, {10, 21}, {11, 21} };
	Check(Unique_Break_Cells(veh_raw, 4, unique_out, 4) == 4, "2x2 vehicle break preserves 4 unique cells");

	// Animation envelopes.
	Check(Crack_Web_Alpha(-0.1f) == 0.0f && Crack_Web_Alpha(0.2f) > 0.9f && Crack_Web_Alpha(Look::CRACK_DURATION_S) == 0.0f, "Crack_Web_Alpha envelope");
	Check(Crack_Flash_Strength(0.0f) == 1.0f && Crack_Flash_Strength(Look::CRACK_FLASH_S) == 0.0f, "Crack_Flash_Strength envelope");
	Check(Break_Floe_Spread(0.0f) == 0.0f && Break_Floe_Spread(2.0f) == 1.0f, "Break_Floe_Spread saturates at 1");
	Check(Refreeze_Alpha(0.0f) < 0.001f && Refreeze_Alpha(Look::REFREEZE_DURATION_S * 0.5f) > 0.99f && Refreeze_Alpha(Look::REFREEZE_DURATION_S) == 0.0f, "Refreeze_Alpha peaks at midpoint");
	Check(Shake_Envelope(0.0f, 0.2f, 2.0f) == 2.0f && Shake_Envelope(0.2f, 0.2f, 2.0f) == 0.0f, "Shake_Envelope decays cleanly");

	// Source wiring invariants.
	std::string const root = OPENTS_SOURCE_DIR;
	std::string const map_cpp = Read_File(root + "/code/map.cpp");
	Check(!map_cpp.empty(), "read code/map.cpp");

	std::string const crack_fn = Slice_Between(map_cpp, "bool MapClass::Crack_Ice(", "bool MapClass::Is_Tile_Water_Ice(");
	Check(crack_fn.find("IceFX::Note_Crack") != std::string::npos, "Crack_Ice notifies IceFX::Note_Crack");
	Check(crack_fn.find("GpuTerrain_Note_Ice_Change") != std::string::npos, "Crack_Ice notifies GpuTerrain_Note_Ice_Change");
	Check(crack_fn.find("Map.Radar_Cell") != std::string::npos, "Crack_Ice updates radar cell");
	Check(crack_fn.find("AnnounceWatch::Ice_Cracked") != std::string::npos, "Crack_Ice notifies AnnounceWatch::Ice_Cracked");

	std::string const break_fn = Slice_Between(map_cpp, "bool MapClass::Break_Ice(", "bool MapClass::Ice_Growth_AI(");
	size_t const check_pos = break_fn.find("Is_Tile_Water_Ice");
	size_t const crack_snd_pos = break_fn.find("IceCrackSounds.Count() > 0");
	Check(check_pos != std::string::npos && crack_snd_pos != std::string::npos && crack_snd_pos > check_pos,
		"Break_Ice plays IceCrackSounds only after Is_Tile_Water_Ice validation");
	size_t const second_crack_snd = break_fn.find("IceCrackSounds.Count() > 0", crack_snd_pos + 1);
	Check(second_crack_snd == std::string::npos, "Break_Ice plays IceCrackSounds at most once per call");
	Check(break_fn.find("IceFX::Note_Break") != std::string::npos, "Break_Ice notifies IceFX::Note_Break");
	Check(break_fn.find("!any_splash_played") != std::string::npos, "Break_Ice plays splash audio when breaking empty ice");

	std::string const shader = Read_File(root + "/code/shaders/fs_gputerrain.sc");
	Check(shader.find("(ice ? ice_w : plain_fade)") != std::string::npos, "fs_gputerrain.sc enables HD relief and ice_line on ice");
	Check(shader.find("art_crevice") != std::string::npos && shader.find("proc_crack") != std::string::npos, "fs_gputerrain.sc darkens cracked ice fissures");

	if (failures == 0) {
		std::printf("IceFXTest: all checks passed\n");
		return 0;
	}
	std::printf("IceFXTest: %d failure(s)\n", failures);
	return 1;
}
