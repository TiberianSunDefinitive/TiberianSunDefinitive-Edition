#include "loadscreen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

std::string Read_File(std::string const & rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return std::string();
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return ss.str();
}

std::string Slice_Function(std::string const & text, char const * start_marker, char const * end_marker)
{
	std::size_t const start = text.find(start_marker);
	if (start == std::string::npos) {
		std::fprintf(stderr, "FAIL: missing start marker: %s\n", start_marker);
		++g_failures;
		return std::string();
	}
	std::size_t const end = text.find(end_marker, start + std::strlen(start_marker));
	if (end == std::string::npos) {
		return text.substr(start);
	}
	return text.substr(start, end - start);
}

LoadScreen::Entry Must_Parse(char const * line)
{
	LoadScreen::Entry e;
	Check(LoadScreen::Parse_Entry(line, e), line);
	return e;
}

void Test_Parse_Entry(void)
{
	auto const e4 = Must_Parse("0,LOAD400C,640,400");
	Check(e4.HasHouseIndex && e4.HouseIndex == 0, "numeric house 0");
	Check(e4.ImageFile == "LOAD400C.PCX", "appends .PCX suffix");
	Check(e4.Width == 640 && e4.Height == 400, "width/height parsed");
	Check(!e4.HasSpPos && !e4.HasMpPos, "4-field entry omits explicit positions");

	auto const e8 = Must_Parse(" 1 , custom_bg.pcx , 800 , 600 , 546 , 239 , 711 , 233 ");
	Check(e8.HasHouseIndex && e8.HouseIndex == 1, "whitespace trimmed numeric house 1");
	Check(e8.ImageFile == "custom_bg.pcx", "preserves existing .pcx extension");
	Check(e8.HasSpPos && e8.SpPos == (LoadScreen::Coord2{546, 239}), "SP position parsed");
	Check(e8.HasMpPos && e8.MpPos == (LoadScreen::Coord2{711, 233}), "MP position parsed");

	auto const named = Must_Parse("Mutants,MUTLOAD,1024,768,0,10,50,60");
	Check(!named.HasHouseIndex && named.HouseName == "Mutants", "named house supported");
	Check(!named.HasSpPos, "zero SP coordinate disables custom SP pos");
	Check(named.HasMpPos && named.MpPos == (LoadScreen::Coord2{50, 60}), "positive MP coordinate kept independently");

	auto const neg_mp = Must_Parse("2,CABAL,800,600,100,200,-1,50");
	Check(neg_mp.HasSpPos && !neg_mp.HasMpPos, "negative MP coord falls back independently");

	char const * bad[] = {
		"",
		nullptr,
		"0",
		"0,LOAD400C",
		"0,LOAD400C,640",
		"0,LOAD400C,640,400,10",
		"0,LOAD400C,640,400,10,20",
		"0,LOAD400C,640,400,10,20,30",
		"0,LOAD400C,640,400,10,20,30,40,50",
		"-1,LOAD400C,640,400",
		",LOAD400C,640,400",
		"0,,640,400",
		"0,../SECRET,640,400",
		"0,sub/LOAD,640,400",
		"0,sub\\LOAD,640,400",
		"0,C:LOAD,640,400",
		"0,LOAD400C,0,400",
		"0,LOAD400C,640,-400",
		"0,LOAD400C,abc,400",
		"0,LOAD400C,640,400,abc,20,30,40"
	};
	for (char const * s : bad) {
		LoadScreen::Entry tmp;
		Check(!LoadScreen::Parse_Entry(s, tmp), s != nullptr ? s : "(null)");
	}
}

void Test_Select_And_Precedence(void)
{
	std::vector<LoadScreen::Entry> ui{
		Must_Parse("0,GDI640,640,480"),
		Must_Parse("0,GDI800A,800,600,500,200,700,210"),
		Must_Parse("0,GDI800B,800,600,510,210,710,220"),
		Must_Parse("0,GDI4K,3840,2160"),
		Must_Parse("1,NOD800,800,600"),
		Must_Parse("2,CABAL800,800,600,400,300,600,300"),
		Must_Parse("Mutants,MUT1024,1024,768,600,400,800,400")
	};
	std::vector<LoadScreen::Entry> map{
		Must_Parse("0,MAPGDI,800,600,111,222,333,444"),
		Must_Parse("0,MAPHUGE,4096,2160")
	};
	std::set<std::string> avail{
		"GDI640.PCX", "GDI800A.PCX", "GDI800B.PCX", "GDI4K.PCX",
		"NOD800.PCX", "CABAL800.PCX", "MUT1024.PCX", "MAPGDI.PCX", "MAPHUGE.PCX"
	};
	auto has = [&](char const * f) { return avail.count(f) > 0; };

	// Equal-area tie-breaking exercises every candidate via local callback.
	auto pick0 = [](std::size_t) { return std::size_t{0}; };
	auto pick1 = [](std::size_t) { return std::size_t{1}; };
	auto const s0 = LoadScreen::Select(ui, {}, false, 0, "GDI", 1024, 768, false, has, pick0);
	auto const s1 = LoadScreen::Select(ui, {}, false, 0, "GDI", 1024, 768, false, has, pick1);
	Check(s0.FromCustomList && s0.ImageFile == "GDI800A.PCX", "largest fitting skips 4K and picks tie 0");
	Check(s0.TextPos == (LoadScreen::Coord2{500 + (1024 - 800) / 2, 200 + (768 - 600) / 2}), "SP pos centered");
	Check(s1.FromCustomList && s1.ImageFile == "GDI800B.PCX", "tie index 1 selects second equal layout");

	// Multiplayer position selected when is_multiplayer is true.
	auto const mp = LoadScreen::Select(ui, {}, false, 0, "GDI", 1024, 768, true, has, pick0);
	Check(mp.TextPos == (LoadScreen::Coord2{700 + (1024 - 800) / 2, 210 + (768 - 600) / 2}), "MP pos centered");

	// Missing largest images fall back to smaller available entry.
	std::set<std::string> partial_avail{"GDI640.PCX"};
	auto has_partial = [&](char const * f) { return partial_avail.count(f) > 0; };
	auto const fb_small = LoadScreen::Select(ui, {}, false, 0, "GDI", 1024, 768, false, has_partial, pick0);
	Check(fb_small.FromCustomList && fb_small.ImageFile == "GDI640.PCX", "missing 800x600 entries fall back to 640x480");

	// Named house match (case-insensitive).
	auto const mut = LoadScreen::Select(ui, {}, false, 5, "mutants", 1280, 768, false, has, pick0);
	Check(mut.FromCustomList && mut.ImageFile == "MUT1024.PCX", "named house match works");

	// Oversized height excluded even if width fits.
	auto const tall = LoadScreen::Select(ui, {}, false, 5, "mutants", 1280, 767, false, has, pick0);
	Check(!tall.FromCustomList, "entry taller than screen excluded");

	// Campaign map overrides UI.INI; non-campaign ignores map entries.
	auto const camp = LoadScreen::Select(ui, map, true, 0, "GDI", 1024, 768, false, has, pick0);
	Check(camp.ImageFile == "MAPGDI.PCX" && camp.TextPos == (LoadScreen::Coord2{111 + 112, 222 + 84}), "campaign map overrides UI.INI");

	auto const non_camp = LoadScreen::Select(ui, map, false, 0, "GDI", 1024, 768, false, has, pick0);
	Check(non_camp.ImageFile == "GDI800A.PCX", "non-campaign ignores map [LoadingScreens]");

	// Campaign map with missing image falls back to UI.INI.
	std::set<std::string> no_map{"GDI800A.PCX"};
	auto has_no_map = [&](char const * f) { return no_map.count(f) > 0; };
	auto const camp_fb = LoadScreen::Select(ui, map, true, 0, "GDI", 1024, 768, false, has_no_map, pick0);
	Check(camp_fb.ImageFile == "GDI800A.PCX", "missing map image falls back to UI.INI");
}

void Test_Builtin_Fallbacks(void)
{
	auto no_files = [](char const *) { return false; };
	auto pick0 = [](std::size_t) { return std::size_t{0}; };
	auto pick1 = [](std::size_t) { return std::size_t{1}; };

	auto const g640x480_sp = LoadScreen::Select({}, {}, true, 0, "GDI", 640, 480, false, no_files, pick0);
	Check(!g640x480_sp.FromCustomList && g640x480_sp.ImageFile == "LOAD480C.PCX", "640x480 GDI fallback C");
	Check(g640x480_sp.TextPos == (LoadScreen::Coord2{436, 192}), "640x480 GDI SP vanilla pos");

	auto const n640x480_mp = LoadScreen::Select({}, {}, false, 1, "Nod", 640, 480, true, no_files, pick1);
	Check(n640x480_mp.ImageFile == "LOAD480B.PCX", "640x480 Nod fallback B");
	Check(n640x480_mp.TextPos == (LoadScreen::Coord2{566, 190}), "640x480 Nod MP vanilla pos");

	auto const g800_sp = LoadScreen::Select({}, {}, true, 0, "GDI", 1024, 768, false, no_files, pick1);
	Check(g800_sp.ImageFile == "LOAD600D.PCX", "1024x768 GDI fallback D");
	Check(g800_sp.TextPos == (LoadScreen::Coord2{546 + 112, 239 + 84}), "1024x768 GDI SP vanilla centered pos");

	auto const n400_sp = LoadScreen::Select({}, {}, true, 1, "Nod", 640, 400, false, no_files, pick0);
	Check(n400_sp.ImageFile == "LOAD400A.PCX", "640x400 Nod fallback A");
	Check(n400_sp.TextPos == (LoadScreen::Coord2{436, 168}), "640x400 Nod SP vanilla pos");

	// Third house uses its letter pair when present, else falls back to house 0.
	auto has_ef = [](char const * f) { return std::strcmp(f, "LOAD600E.PCX") == 0; };
	auto const h2_custom = LoadScreen::Select({}, {}, false, 2, "Cabal", 800, 600, false, has_ef, pick0);
	Check(h2_custom.ImageFile == "LOAD600E.PCX", "house 2 uses LOAD600E.PCX when available");
	auto const h2_fb = LoadScreen::Select({}, {}, false, 2, "Cabal", 800, 600, false, no_files, pick0);
	Check(h2_fb.ImageFile == "LOAD600C.PCX", "unsupported house 2 falls back to LOAD600C.PCX");
	auto const neg_fb = LoadScreen::Select({}, {}, false, -1, "", 800, 600, false, no_files, pick0);
	Check(neg_fb.ImageFile == "LOAD600C.PCX", "negative house falls back to LOAD600C.PCX");

	auto const tiny = LoadScreen::Builtin_Text_Pos(500, 300, 500, 300, 0, false);
	Check(tiny.X >= 0 && tiny.X < 500 && tiny.Y >= 0 && tiny.Y < 300, "custom layout fallback stays inside screen");
}

void Test_Source_Contracts(void)
{
	std::string const scenario_cpp = Read_File("code/scenario.cpp");
	std::string const uicontrol_cpp = Read_File("code/uicontrol.cpp");

	std::string const pick_fn = Slice_Function(scenario_cpp, "\nchar const * Pick_Load_Background_Name(", "\nvoid Multiplayer_Last_Minute_Fixups(");
	Check(pick_fn.find("Random_Pick(") == std::string::npos, "Pick_Load_Background_Name avoids synchronized Random_Pick");
	Check(pick_fn.find("Scen->RandomNumber") == std::string::npos, "Pick_Load_Background_Name avoids Scen->RandomNumber");
	Check(pick_fn.find("NonCriticalRandomNumber") != std::string::npos, "Pick_Load_Background_Name uses NonCriticalRandomNumber");
	Check(pick_fn.find("Session.Type == GAME_NORMAL && !Scen->IsRandom") != std::string::npos, "map [LoadingScreens] restricted to non-random campaigns");

	std::size_t const call_pick = scenario_cpp.find("Pick_Load_Background_Name(prog_bar_pos, name)");
	std::size_t const call_custom = scenario_cpp.find("Apply_Custom_Load_Screen(background, prog_bar_pos)", call_pick);
	Check(call_pick != std::string::npos && call_custom != std::string::npos && call_custom > call_pick,
		"CustomLoadScreen runs after Pick_Load_Background_Name to keep top precedence");

	Check(uicontrol_cpp.find("Read_Loading_Screen_Section(ini, LoadingScreens)") != std::string::npos,
		"UIControlsClass::Read_INI parses [LoadingScreens]");

	// A machine that lays out a random map again sends one figure many times. The wait counts from its last report, but not
	// from those of a machine that is ready, which come every second.
	std::string const wait_fn = Slice_Function(scenario_cpp, "\nbool Wait_For_Players_To_Load(void)", "\n}");
	Check(wait_fn.find("current_progress != last_progress || Session.LoadReports != last_reports") != std::string::npos,
		"each report of a machine that is still loading starts the wait anew");
	std::string const report = Slice_Function(Read_File("code/conquer.cpp"), "case NET_PROGRESS_REPORT:", "break;");
	Check(report.find("Session.GPacket.Progress.Percent < 100") != std::string::npos && report.find("Session.LoadReports++") != std::string::npos,
		"a report of a machine that is ready is no such sign");
}

}

int main(void)
{
	Test_Parse_Entry();
	Test_Select_And_Precedence();
	Test_Builtin_Fallbacks();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "LoadScreenTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("LoadScreenTest PASSED\n");
	return EXIT_SUCCESS;
}
