// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "liveplayrules.h"

#include <cstdio>
#include <initializer_list>

namespace {

using namespace LivePlay;

int Failures = 0;

void Check(bool ok, char const * name)
{
	if (!ok) {
		std::printf("Map editor failed: %s\n", name);
		++Failures;
	}
}


void Sessions()
{
	for (int bits = 0; bits < 256; ++bits) {
		SessionCheck const check{bool(bits & 1), bool(bits & 2), bool(bits & 4), bool(bits & 8), bool(bits & 16),
			bool(bits & 32), bool(bits & 64)};
		Transport control;
		control.Start(bool(bits & 128), check);
		Check(control.Active() == (bits == 129), "only explicit offline solo (skirmish or mission) is allowed");
	}
	SessionCheck const solo{};
	Check(!solo.LocalSolo && !solo.Allowed(), "default session check is disallowed");
	SessionCheck const ok{true, false, false, false, false, false, false};
	Check(ok.LocalSolo && ok.Allowed(), "local solo session is allowed");
}


void Controls()
{
	Transport control;
	control.Request_Pause();
	control.Advance(true);
	control.Boundary(true);
	Check(!control.Active(), "ordinary games stay inactive");
	control.Start(true, {true});
	Check(control.Editing(), "starts paused");
	control.Advance(true);
	Check(!control.Editing() && control.State == Mode::STEP, "step releases a tick");
	control.Boundary(false);
	Check(control.Editing(), "step stops at next boundary");
	control.Boundary(false);
	Check(control.Editing(), "paused frame stays paused");
	control.Advance(false);
	control.Boundary(false);
	Check(control.Running(), "play keeps running");
	control.Request_Pause();
	Check(control.Running(), "input cannot interrupt a simulation tick");
	control.Boundary(false);
	Check(control.Editing(), "pause takes effect between ticks");
	control.Advance(false);
	control.Request_Pause();
	control.Boundary(true);
	control.Advance(true);
	control.Advance(false);
	Check(control.State == Mode::FINISHED && control.Editing(), "result takes priority over pause and play");
	control.Start(false, {true});
	Check(!control.Active() && !control.PauseRequested, "restart clears the editor");
}


void Moments()
{
	LivePlay::Timeline time;
	Check(time.Stands_On(Point::START) && !time.Can_Return(Point::START) && !time.Can_Return(Point::MARK),
		"a new battle stands on its starting setup with nothing to go back to");
	time.Keep(Point::START, 5);
	Check(time.Stands_On(Point::START) && !time.Can_Return(Point::START), "nothing to reset before time moves");
	time.Leave();
	Check(time.Can_Return(Point::START) && !time.Can_Return(Point::MARK), "reset opens once time has moved");

	time.Keep(Point::MARK, 90);
	Check(time.Stands_On(Point::MARK) && time.Frame(Point::START) == 5 && time.Frame(Point::MARK) == 90,
		"a mark leaves the starting setup alone");
	Check(time.Can_Return(Point::START) && !time.Can_Return(Point::MARK), "reset still leads to the start from a mark");
	time.Leave();
	Check(time.Can_Return(Point::START) && time.Can_Return(Point::MARK), "both moments can be reached later on");
	time.Stand(Point::START);
	Check(!time.Can_Return(Point::START) && time.Can_Return(Point::MARK), "the mark outlives a reset");

	time.Keep(Point::MARK, 5);
	Check(time.Stands_On(Point::START) && time.Can_Return(Point::MARK), "a mark on the starting setup is a copy of it");
	time.Leave();
	time.Keep(Point::MARK, 200);
	Check(time.Stands_On(Point::MARK) && time.Frame(Point::MARK) == 200, "a later mark takes the place of the earlier one");

	time.Change();
	Check(time.Changed && !time.Stands_On(Point::MARK) && time.Can_Return(Point::MARK), "what is changed on a mark is no part of it");
	time.Keep(Point::MARK, 200);
	Check(!time.Changed && time.Stands_On(Point::MARK) && !time.Can_Return(Point::MARK), "until it is marked again");
	time.Change();
	time.Leave();
	Check(!time.Changed && time.Can_Return(Point::MARK), "once time moves, the battle is past the mark");
	time.Change();
	Check(!time.Changed, "and a change there has nothing to do with it");
	time.Stand(Point::START);
	time.Change();
	Check(time.Stands_On(Point::START) && !time.Can_Return(Point::START), "what is changed on the starting setup belongs to it");
}


void Buttons()
{
	Box const whole{0, 0, Bar::WIDTH, Bar::HEIGHT};
	int last = Bar::STATE.X + Bar::STATE.W;
	for (Bar::Button const & button : Bar::BUTTONS) {
		Box const & area = button.Area;
		Check(whole.Contains(area.X, area.Y) && whole.Contains(area.X + area.W - 1, area.Y + area.H - 1), "button inside the bar");
		Check(area.X >= last, "buttons stand beside one another, after the state");
		last = area.X + area.W;
		// What is clicked is what is drawn there, up to its corners and no further.
		for (int x : {area.X, area.X + area.W / 2, area.X + area.W - 1}) {
			for (int y : {area.Y, area.Y + area.H - 1}) Check(Bar::Pick(x, y) == button.Id, "a button is clicked where it is drawn");
		}
		Check(Bar::Pick(area.X, area.Y - 1) == Action::NONE && Bar::Pick(area.X - 1, area.Y) == Action::NONE, "beside it nothing is");
		Box const again = Bar::Of(button.Id);
		Check(again.X == area.X && again.W == area.W, "a button is found by its name");
		Check(Repeats(button.Id) == (button.Id == Action::STEP), "a double click runs two frames, and works any other button once");
	}
	Check(!Repeats(Action::MOVE) && !Repeats(Action::COPY) && !Repeats(Action::REMOVE) && Repeats(Action::UNDO) && Repeats(Action::PAGE),
		"nor does it put away the tool it has just taken");
	Check(Hit{Action::TAB, 2} == Hit{Action::TAB, 2} && !(Hit{Action::TAB, 2} == Hit{Action::TAB, 3}), "two tabs are two buttons");
	Check(Bar::Of(Action::CARD).W == 0 && Bar::Of(Action::NONE).W == 0, "the sidebar's things are not on the bar");
	Check(Bar::Of(Action::SCRIPTING).X > Bar::DIVIDER_X && Bar::Of(Action::BOOKMARK).X + Bar::Of(Action::BOOKMARK).W < Bar::DIVIDER_X,
		"scripting and save buttons stand after a gap");
	Check(Bar::WIDTH == 1650 && Bar::Of(Action::SETTINGS).X > Bar::Of(Action::SCRIPTING).X
		&& Bar::Of(Action::SETTINGS).X + Bar::Of(Action::SETTINGS).W < Bar::Of(Action::SAVE).X,
		"SETTINGS sits between SCRIPTING and SAVE in the 1650 u bar");
	Check((Bar::WIDTH + 1) / 2 <= 1280 - 147 - 300 && Bar::WIDTH <= 3840 - 440,
		"bar fits beside the sidebar at 720p (with >300 px spare) and 4K");
}


void Permissions()
{
	Timeline time;
	time.Keep(Point::START, 0);
	Action const held[] = {Action::MOVE, Action::COPY, Action::REMOVE, Action::CARD};
	Action const looking[] = {Action::TAB, Action::SIDE, Action::PAGE};
	Action const going[] = {Action::PLAY, Action::STEP, Action::BOOKMARK};
	for (Mode mode : {Mode::OFF, Mode::EDIT, Mode::RUN, Mode::STEP, Mode::FINISHED}) {
		bool const still = mode == Mode::EDIT || mode == Mode::STEP;
		for (Action id : held) Check(Allowed(id, mode, time, true) == still, "units are changed only while time is held");
		for (Action id : looking) Check(Allowed(id, mode, time, true) == (still || mode == Mode::FINISHED), "the sidebar can be looked through whenever it is there");
		for (Action id : going) Check(Allowed(id, mode, time, true) == (still || mode == Mode::RUN), "a battle that is over does not go on");
		Check(!Allowed(Action::UNDO, mode, time, false) && Allowed(Action::UNDO, mode, time, true) == still, "Undo needs a change of this pause");
		Check(!Allowed(Action::NONE, mode, time, true), "nothing is never allowed");
		Check(!Allowed(Action::RESET, mode, time, true) && !Allowed(Action::RETURN, mode, time, true), "no way back to where the battle stands");
	}
	time.Leave();
	time.Keep(Point::MARK, 40);
	time.Leave();
	for (Mode mode : {Mode::EDIT, Mode::RUN, Mode::STEP, Mode::FINISHED}) {
		Check(Allowed(Action::RESET, mode, time, false) && Allowed(Action::RETURN, mode, time, false), "both moments can be reached at any time");
	}
	Check(!Allowed(Action::RESET, Mode::OFF, time, false) && !Allowed(Action::RETURN, Mode::OFF, time, false), "but not without the editor");

	Action const file_actions[] = {Action::SCRIPTING, Action::SETTINGS, Action::SAVE, Action::SAVE_AS};
	for (Mode mode : {Mode::OFF, Mode::EDIT, Mode::RUN, Mode::STEP, Mode::FINISHED}) {
		bool const held_or_over = mode == Mode::EDIT || mode == Mode::STEP || mode == Mode::FINISHED;
		for (Action id : file_actions) {
			Check(Allowed(id, mode, time, false, true, false) == held_or_over, "scripting and save open while held, grey while running");
			Check(!Allowed(id, mode, time, false, false, false), "random map disables scripting and save");
		}
	}
	Timeline fresh;
	Check(!Allowed(Action::RESET, Mode::EDIT, fresh, false, true, false), "fresh start has nothing to reset");
	Check(Allowed(Action::RESET, Mode::EDIT, fresh, false, true, true), "pending scripting edits enable reset");
}


void Unit_Diffs()
{
	UnitRecord const tank{UnitKind::VEHICLE, "MMCH", "0:GDI", 1000, 2000, 0, 96, false};
	UnitRecord const rifle{UnitKind::INFANTRY, "E1", "0:GDI", 1200, 2200, 0, 0, false};
	UnitRecord const nod{UnitKind::VEHICLE, "BGGY", "Nod", 3000, 4000, 0, 224, false};
	UnitRecord const bridge{UnitKind::INFANTRY, "E1", "0:GDI", 1200, 2200, 416, 0, true};

	// Unchanged list, including reordered duplicates and INI case differences.
	{
		UnitRecord lower = tank;
		lower.Type = "mmch";
		lower.House = "0:gdi";
		UnitChanges const diff = Diff_Units({tank, rifle, tank, rifle}, {rifle, lower, rifle, tank});
		Check(diff.Removed.empty() && diff.Added.empty(), "equal units cancel regardless of order or case");
	}

	// Many equal units on a list: removing one of three leaves two matched and one removed.
	{
		UnitChanges const diff = Diff_Units({rifle, rifle, rifle}, {rifle, rifle});
		Check(diff.Removed.size() == 1 && Same_Unit(diff.Removed[0], rifle) && diff.Added.empty(),
			"removing one of three equal units reports one removal");
	}

	// Many equal units on a list: adding two to one leaves one matched and two added.
	{
		UnitChanges const diff = Diff_Units({rifle}, {rifle, rifle, rifle});
		Check(diff.Removed.empty() && diff.Added.size() == 2 && Same_Unit(diff.Added[0], rifle) && Same_Unit(diff.Added[1], rifle),
			"placing two copies beside an equal unit reports two additions");
	}

	// Moved unit: old spot removed, new spot added.
	{
		UnitRecord moved = tank;
		moved.X += 256;
		UnitChanges const diff = Diff_Units({tank, rifle}, {moved, rifle});
		Check(diff.Removed.size() == 1 && Same_Unit(diff.Removed[0], tank)
			&& diff.Added.size() == 1 && Same_Unit(diff.Added[0], moved),
			"moving a unit reports its old spot removed and new spot added");
	}

	// Bridge flag, facing and kind distinguish otherwise identical records.
	{
		UnitChanges const diff = Diff_Units({rifle}, {bridge});
		Check(diff.Removed.size() == 1 && diff.Added.size() == 1, "on-bridge differs from ground");
	}

	// Combined: removed, placed, moved, and equal units keep order.
	{
		UnitRecord moved = tank;
		moved.Y += 512;
		UnitChanges const diff = Diff_Units({tank, rifle, rifle, nod}, {rifle, moved, bridge});
		Check(diff.Removed.size() == 3 && Same_Unit(diff.Removed[0], tank) && Same_Unit(diff.Removed[1], rifle) && Same_Unit(diff.Removed[2], nod),
			"combined removals keep baseline order");
		Check(diff.Added.size() == 2 && Same_Unit(diff.Added[0], moved) && Same_Unit(diff.Added[1], bridge),
			"combined additions keep current order");
	}

	// Filtering out units whose house or type is gone after a map edit.
	{
		UnitRecord const vanished_type{UnitKind::VEHICLE, "GONE", "0:GDI", 500, 600, 0, 0, false};
		int skipped = 0;
		std::vector<UnitRecord> const kept = Filter_Units({tank, nod, vanished_type, rifle},
			[](UnitKind, std::string_view type) {return Compare_NoCase(type, "GONE") != 0;},
			[](std::string_view house) {return Compare_NoCase(house, "0:GDI") == 0;},
			skipped);
		Check(kept.size() == 2 && Same_Unit(kept[0], tank) && Same_Unit(kept[1], rifle) && skipped == 2,
			"missing house and missing type are skipped and counted");
		Check(Restart_Summary(0).empty(), "zero skipped gives empty note");
		Check(Restart_Summary(1) == "1 unit could not be placed.", "one skipped gives singular note");
		Check(Restart_Summary(skipped) == "2 units could not be placed.", "many skipped gives plural note");
	}
}


void Session_Rules()
{
	Check(Default_Save_Title("  Tiberium Garden  ", false) == "Tiberium Garden 2", "stock map appends space 2");
	Check(Default_Save_Title("  My Map  ", true) == "My Map", "own map keeps its name");
	Check(Default_Save_Title("   ", false).empty(), "blank title stays empty");
	std::string const long_name(43, 'A');
	std::string const stock_long = Default_Save_Title(long_name, false);
	Check(stock_long.size() == 43 && stock_long.substr(41) == " 2", "long stock name fits 43 bytes with suffix");
	// Multibyte UTF-8 boundary check: 40 ASCII + 2-byte U+00E4 (total 42 bytes) -> budget 41 cuts before U+00E4 -> 40 + " 2".
	std::string const utf8_edge = std::string(40, 'x') + "\xC3\xA4";
	std::string const utf8_cut = Default_Save_Title(utf8_edge, false, 43);
	Check(utf8_cut == std::string(40, 'x') + " 2", "truncation never splits a multibyte UTF-8 character");

	Check(Same_Path_NoCase("Maps\\Custom\\Test.map", "maps/custom/TEST.MAP"), "paths compare case and slash insensitively");
	Check(!Same_Path_NoCase("Maps\\Custom\\Test.map", "Maps\\Custom\\Missions\\Test.map"), "different folders do not match");

	Check(std::string_view(Save_Notice()) == "Saved.", "save notice is simply Saved.");

	std::vector<ObjectKey> const objs = {
		{"Units", "MMCH", "GDI", 10, 20},
		{"Infantry", "E1", "Nod", 15, 25},
		{"Infantry", "E1", "GDI", 15, 25},
		{"Structures", "GAPOWR", "GDI", 30, 40},
		{"Infantry", "E2", "GDI", 50, 60, 2},
		{"Infantry", "E2", "GDI", 50, 60, 3},
		{"Infantry", "E2", "Nod", 50, 60, 4},
	};
	Check(Match_Object_Index(objs, "Infantry", "E2", 50, 60, "GDI", 3) == 5, "tells two soldiers of one cell apart");
	Check(Match_Object_Index(objs, "Infantry", "E2", 50, 60, "GDI", 4) == 4, "the house counts more than the spot");
	Check(Match_Object_Index(objs, "Infantry", "E2", 50, 60, "GDI", 1) == 4, "falls back to the first of the house");
	Check(Match_Object_Index(objs, "units", "mmch", 10, 20, "GDI") == 0, "matches unit ignoring case");
	Check(Match_Object_Index(objs, "Infantry", "E1", 15, 25, "GDI") == 2, "prefers matching house on shared cell");
	Check(Match_Object_Index(objs, "Infantry", "E1", 15, 25, "Neutral") == 1, "falls back to first match on cell when house differs");
	Check(Match_Object_Index(objs, "Structures", "GAPOWR", 30, 40, "GDI") == 3, "matches structure");
	Check(Match_Object_Index(objs, "Units", "MMCH", 11, 20, "GDI") == -1, "wrong cell returns -1");
	Check(Match_Object_Index(objs, "Terrain", "TREE01", 10, 20) == -1, "missing object returns -1");
}


void Ground_Rules()
{
	Timeline time;
	Check(Can_Edit_Ground(Mode::EDIT, time, true), "ground can be edited at start on a file-backed map");
	Check(!Can_Edit_Ground(Mode::EDIT, time, false), "ground cannot be edited on a random map");
	Check(std::string_view(Ground_Blocked_Reason(Mode::EDIT, time, false)) == "A random map has no file.", "random map reason");
	Check(!Can_Edit_Ground(Mode::RUN, time, true), "ground cannot be edited while running");
	Check(!Can_Edit_Ground(Mode::FINISHED, time, true), "ground cannot be edited when battle is over");
	time.Keep(Point::START, 0);
	time.Leave();
	Check(!Can_Edit_Ground(Mode::EDIT, time, true), "ground cannot be edited after time has run");
	Check(std::string_view(Ground_Blocked_Reason(Mode::EDIT, time, true)) == "Reset first.", "after time has run asks to reset first");
	Check(Repeats(Action::REDO), "redo repeats like undo");
	Check(!Allowed(Action::REDO, Mode::EDIT, time, false, true, false, false), "redo disabled when nothing undone");
	Check(Allowed(Action::REDO, Mode::EDIT, time, false, true, false, true), "redo enabled when undone step exists");

	int x = 0, y = 0;
	Check(Parse_Area_Entry("Units", "0", "GDI,MMCH,256,42,67,64,Guard,None,0,0,0,3", true, x, y) && x == 42 && y == 67,
		"parses NewINIFormat=4 unit coordinates");
	Check(Shift_Area_Value("Units", "GDI,MMCH,256,42,67,64,Guard,None,0,0,0,3", 50, 75, true)
		== "GDI,MMCH,256,50,75,64,Guard,None,0,0,0,-1",
		"shifts unit coordinates and clears Follows index");
	Check(Shift_Area_Value("Units", "GDI,MMCH,256,42,67,64,Guard,None,0,0,0,-1", 50, 75, true)
		== "GDI,MMCH,256,50,75,64,Guard,None,0,0,0,-1",
		"shifts unit keeping -1 Follows");
	Check(Parse_Area_Entry("Structures", "5", "Neutral,CABHUT,256,12,34,0,None,0,0,1,0,0,None,None,None,0,0", true, x, y) && x == 12 && y == 34,
		"parses structure coordinates");
	Check(Shift_Area_Value("Structures", "Neutral,CABHUT,256,12,34,0,None,0,0,1,0,0,None,None,None,0,0", 20, 40, true)
		== "Neutral,CABHUT,256,20,40,0,None,0,0,1,0,0,None,None,None,0,0",
		"shifts structure coordinates preserving flags");
	Check(Parse_Area_Entry("Units", "0", "GDI,MMCH,256,2580,64,Guard,None,0,0,0,2", false, x, y) && x == 20 && y == 20,
		"parses legacy 128-stride unit cell");
	Check(Shift_Area_Value("Units", "GDI,MMCH,256,2580,64,Guard,None,0,0,0,2", 25, 30, false)
		== "GDI,MMCH,256,3865,64,Guard,None,0,0,0,-1",
		"shifts legacy 128-stride unit cell and clears Follows");
	Check(Parse_Area_Entry("Terrain", "67042", "TREE01", true, x, y) && x == 42 && y == 67,
		"parses NewINIFormat=4 terrain key");
	Check(!Parse_Area_Entry("Terrain", "67042", "None", true, x, y), "ignores None terrain");
	Check(Parse_Area_Entry("Smudge", "1", "CRATER01,15,25,0", true, x, y) && x == 15 && y == 25,
		"parses smudge coordinates");
	Check(Shift_Area_Value("Smudge", "CRATER01,15,25,0", 18, 29, true) == "CRATER01,18,29,0",
		"shifts smudge coordinates");
	Check(!Parse_Area_Entry("Waypoints", "0", "67042", true, x, y) && !Parse_Area_Entry("CellTags", "67042", "01000000", true, x, y),
		"excludes waypoints and cell tags from area copy");

	std::vector<std::string> keys = {"0", "1", "42", "7"};
	int hint = 0;
	Check(Next_Free_Object_Key(keys, hint) == "43" && Next_Free_Object_Key(keys, hint) == "44",
		"allocates strictly fresh numeric keys");
	Check(Format_Structure_Value("Neutral", "CABHUT", 123, 115, true)
		== "Neutral,CABHUT,256,123,115,0,None,0,0,1,0,0,None,None,None,0,0",
		"formats CABHUT entry like the engine");

	Check(int(GroundKind::COUNT) == 9, "ground tab has 9 kinds");
	Check(int(GroundKind::TILES) == 0 && int(GroundKind::HEIGHT) == 1 && int(GroundKind::CLIFFS) == 2
		&& int(GroundKind::SHORES) == 3 && int(GroundKind::ROADS) == 4 && int(GroundKind::RAMPS) == 5
		&& int(GroundKind::BRIDGES) == 6 && int(GroundKind::TUNNELS) == 7 && int(GroundKind::AREA) == 8,
		"step 4 kinds stand in front of roads in exact order");
	Check(Kind_Row_Count(5) == 1 && Kind_Per_Row(5) == 5, "5 kinds sit on one row");
	Check(Kind_Row_Count(9) == 2 && Kind_Per_Row(9) == 5, "9 kinds break into 5 + 4 across two rows");
	Check(Cycle_Index(0, 5, 1) == 1 && Cycle_Index(4, 5, 1) == 0 && Cycle_Index(0, 5, -1) == 4
		&& Cycle_Index(2, 5, -1) == 1,
		"brush size and variant cycling wraps cleanly both ways");
}


void Editor_Bar_Rules()
{
	// Cell readout formatting and plain ground names.
	Check(Format_Cell_Label(48, 108) == "Cell 48, 108", "cell label matches exact format");
	Check(std::string_view(Ground_Kind_Name(0, false)) == "Clear", "clear ground name");
	Check(std::string_view(Ground_Kind_Name(1, false)) == "Road", "road ground name");
	Check(std::string_view(Ground_Kind_Name(2, false)) == "Water", "water ground name");
	Check(std::string_view(Ground_Kind_Name(3, false)) == "Rock", "rock ground name");
	Check(std::string_view(Ground_Kind_Name(6, false)) == "Beach", "beach ground name");
	Check(std::string_view(Ground_Kind_Name(7, false)) == "Rough", "rough ground name");
	Check(std::string_view(Ground_Kind_Name(10, false)) == "Tunnel", "tunnel ground name");
	Check(std::string_view(Ground_Kind_Name(0, true)) == "Bridge", "bridge overrides clear ground");
	Check(std::string_view(Ground_Kind_Name(-1, false)) == "Ground", "unknown land falls back to Ground");

	auto check_no_overlap = [](EditorBarLayout const & lo, float design_w, char const * msg) {
		bool ok = lo.Options.X >= 0.0f && lo.Options.X + lo.Options.W <= design_w
			&& lo.Selection.X >= lo.Options.X + lo.Options.W
			&& lo.Selection.X + lo.Selection.W <= design_w;
		float prev_end = lo.Selection.X + lo.Selection.W;
		for (BarBox const & b : lo.Items) {
			if (b.W <= 0.0f || b.H != 72.0f || b.Y != 12.0f) ok = false;
			if (b.X < prev_end - 0.001f || b.X + b.W > design_w + 0.001f) ok = false;
			prev_end = b.X + b.W;
		}
		for (size_t g = 1; g < lo.Groups.size(); ++g) {
			if (lo.Groups[g].first < lo.Groups[g - 1].second - 0.001f) ok = false;
		}
		Check(ok, msg);
	};

	// Empty Zone 3 (nothing in hand, nothing selected).
	{
		EditorBarLayout const empty = Layout_Editor_Bar(3400.0f, {});
		Check(empty.Options.X == 24.0f && empty.Options.W == 72.0f && empty.Options.Y == 12.0f && empty.Options.H == 72.0f,
			"options gear stays at exact battle position");
		Check(empty.Selection.X == 136.0f && empty.Selection.W == 420.0f, "selection well keeps battle width and place");
		Check(empty.Items.empty() && empty.Groups.size() == 2 && empty.ShowWords, "empty bar has only Options and Selection wells");
		check_no_overlap(empty, 3400.0f, "empty bar at 4K has no overlap");
	}

	// Tiles brush: 5 sizes (group 0) + Fill (group 1).
	std::vector<BarOption> tiles_opts;
	for (int sz : {1, 2, 3, 5, 7}) {
		tiles_opts.push_back({std::to_string(sz), BarSign::NONE, BarKind::NUMBER, "[ / ]", "", "", sz == 3, true, 0, BarAction::BRUSH_SIZE, sz});
	}
	tiles_opts.push_back({"Fill", BarSign::FILL, BarKind::BUTTON, "F", "Fill", "", false, true, 1, BarAction::TILE_FILL, 0});
	std::vector<EditorBarItemSpec> const tiles_specs = Editor_Bar_Item_Specs(tiles_opts);
	for (float dw : {3400.0f, 3402.0f, 2439.0f, 2261.0f}) {
		EditorBarLayout const lo = Layout_Editor_Bar(dw, tiles_specs);
		Check(lo.ShowWords && lo.Items.size() == 6 && lo.Groups.size() == 4, "Tiles options show words and split sizes from Fill");
		check_no_overlap(lo, dw, "Tiles options fit 4K, 720p, 1280x960 and 1280x1024 without overlap");
	}

	// Narrow screen degradation: words drop FIRST while signs keep full 72 u width before gaps or selection shrink.
	std::vector<BarOption> many_opts;
	for (int i = 0; i < 8; ++i) {
		many_opts.push_back({"Option " + std::to_string(i), BarSign::VARIANT, BarKind::BUTTON, "R", "", "", i == 0, true, i / 4, BarAction::EDGE_VARIANT, 1});
	}
	std::vector<EditorBarItemSpec> const many_specs = Editor_Bar_Item_Specs(many_opts);
	{
		EditorBarLayout const wide = Layout_Editor_Bar(3400.0f, many_specs);
		Check(wide.ShowWords && wide.Items.front().W == 116.0f, "wide screen keeps words on all 8 option buttons");
		check_no_overlap(wide, 3400.0f, "8 option buttons fit cleanly at 4K");

		// At design_w = 1320: full (1644 u) overflows, compact (1292 u) fits -> words drop first, signs stay 72 u and selection stays 420 u!
		EditorBarLayout const narrow = Layout_Editor_Bar(1320.0f, many_specs);
		Check(!narrow.ShowWords && narrow.Items.front().W == 72.0f && narrow.Selection.W == 420.0f && narrow.Gap == 40.0f,
			"short room drops words first while signs stay full 72 u");
		check_no_overlap(narrow, 1320.0f, "compact sign-only layout never overlaps");

		// Extreme narrow screen: still never overlaps or exceeds width.
		for (float dw : {1100.0f, 900.0f, 720.0f}) {
			EditorBarLayout const cramped = Layout_Editor_Bar(dw, many_specs);
			Check(!cramped.ShowWords && cramped.Items.size() == 8, "extreme narrow keeps all 8 sign buttons without words");
			check_no_overlap(cramped, dw, "extreme narrow layout never overlaps or clips");
		}
	}

	// Units selected orders layout: joined segmented stances touch with zero gap, groups keep separation.
	std::vector<EditorBarItemSpec> order_specs = {
		{BarKind::BUTTON, 0, false, 72.0f, 72.0f, 44.0f},	// Select type
		{BarKind::BUTTON, 1, false, 72.0f, 72.0f, 44.0f},	// Stop
		{BarKind::BUTTON, 1, false, 72.0f, 72.0f, 44.0f},	// Scatter
		{BarKind::BUTTON, 1, false, 72.0f, 72.0f, 44.0f},	// Deploy
		{BarKind::BUTTON, 2, false, 72.0f, 72.0f, 44.0f},	// Attack-move
		{BarKind::BUTTON, 2, false, 72.0f, 72.0f, 44.0f},	// Reverse
		{BarKind::BUTTON, 3, false, 72.0f, 72.0f, 44.0f},	// Aggressive
		{BarKind::BUTTON, 3, true,  72.0f, 72.0f, 44.0f},	// Guard (joined)
		{BarKind::BUTTON, 3, true,  72.0f, 72.0f, 44.0f},	// Hold ground (joined)
		{BarKind::BUTTON, 3, true,  72.0f, 72.0f, 44.0f},	// Hold fire (joined)
		{BarKind::BUTTON, 4, false, 72.0f, 72.0f, 44.0f},	// Prone
	};
	for (float dw : {3400.0f, 2261.0f, 1280.0f, 960.0f}) {
		EditorBarLayout const ord = Layout_Editor_Bar(dw, order_specs);
		Check(ord.Items.size() == order_specs.size() && ord.Groups.size() == 7, "orders layout preserves all 5 order groups");
		Check(ord.Items[7].X == ord.Items[6].X + ord.Items[6].W
			&& ord.Items[8].X == ord.Items[7].X + ord.Items[7].W
			&& ord.Items[9].X == ord.Items[8].X + ord.Items[8].W,
			"segmented stance buttons stay joined with zero gap");
		check_no_overlap(ord, dw, "units-selected order bar never overlaps");
	}
}


void Object_UI_Rules()
{
	// 6 editor tabs and 6 feature kinds in 3 + 3 rows.
	Check(EDITOR_TAB_COUNT == 6 && STRUCTURES_TAB == 0 && DEFENCES_TAB == 1 && INFANTRY_TAB == 2
		&& VEHICLE_TAB == 3 && GROUND_TAB == 4 && FEATURES_TAB == 5,
		"editor exposes all 6 tabs in order");
	Check(int(FeatureKind::COUNT) == 6 && int(FeatureKind::TREES) == 0 && int(FeatureKind::TIBERIUM) == 1
		&& int(FeatureKind::WALLS) == 2 && int(FeatureKind::OVERLAYS) == 3 && int(FeatureKind::SMUDGES) == 4
		&& int(FeatureKind::STARTS) == 5,
		"features tab has 6 kinds in order");
	Check(Kind_Row_Count(int(FeatureKind::COUNT)) == 2 && Kind_Per_Row(int(FeatureKind::COUNT)) == 3,
		"6 feature kinds break into 3 + 3 rows");

	// Health stepping (100% -> 75% -> 50% -> 25% -> 100%) and percentage formatting.
	Check(Step_Health_Value(256) == 192 && Step_Health_Value(192) == 128
		&& Step_Health_Value(128) == 64 && Step_Health_Value(64) == 256,
		"health cycles 100% -> 75% -> 50% -> 25% -> 100%");
	Check(Format_Health_Percent(256) == "100%" && Format_Health_Percent(192) == "75%"
		&& Format_Health_Percent(128) == "50%" && Format_Health_Percent(64) == "25%",
		"health formats as plain percentages");

	auto check_no_overlap = [](EditorBarLayout const & lo, float design_w, char const * msg) {
		bool ok = lo.Options.X >= 0.0f && lo.Options.X + lo.Options.W <= design_w
			&& lo.Selection.X >= lo.Options.X + lo.Options.W
			&& lo.Selection.X + lo.Selection.W <= design_w;
		float prev_end = lo.Selection.X + lo.Selection.W;
		for (BarBox const & b : lo.Items) {
			if (b.W <= 0.0f || b.H != 72.0f || b.Y != 12.0f) ok = false;
			if (b.X < prev_end - 0.001f || b.X + b.W > design_w + 0.001f) ok = false;
			prev_end = b.X + b.W;
		}
		for (size_t g = 1; g < lo.Groups.size(); ++g) {
			if (lo.Groups[g].first < lo.Groups[g - 1].second - 0.001f) ok = false;
		}
		Check(ok, msg);
	};

	// Combined Zone 3: 5 object property buttons (group 0) + 12 player order buttons (groups 10..14).
	std::vector<BarOption> prop_opts = {
		{"You", BarSign::SIDE, BarKind::BUTTON, "", "Side", "", false, true, 0, BarAction::OBJ_SIDE, 1},
		{"SE", BarSign::FACING, BarKind::BUTTON, "R", "Facing", "", false, true, 0, BarAction::OBJ_FACING, 1},
		{"100%", BarSign::HEALTH, BarKind::BUTTON, "", "Health", "", false, true, 0, BarAction::OBJ_HEALTH, 1},
		{"Rookie", BarSign::RANK, BarKind::BUTTON, "", "Rank", "", false, true, 0, BarAction::OBJ_RANK, 1},
		{"More...", BarSign::MORE, BarKind::BUTTON, "F8", "Properties", "", false, true, 0, BarAction::OBJ_MORE, 0},
	};
	std::vector<EditorBarItemSpec> combined = Editor_Bar_Item_Specs(prop_opts);
	std::initializer_list<std::pair<int, bool>> const orders = {
		{10, false}, {11, false}, {11, false}, {11, false}, {12, false}, {12, false},
		{13, false}, {13, true}, {13, true}, {13, true}, {14, false}, {14, false}
	};
	for (auto const & [grp, joined] : orders) {
		combined.push_back({BarKind::BUTTON, grp, joined, 72.0f, 72.0f, 44.0f});
	}

	// 1280x720 (design_w = 3396 u): all 5 properties (with words) + all 12 orders fit cleanly.
	{
		EditorBarLayout const lo = Layout_Editor_Bar(3396.0f, combined);
		Check(lo.ShowWords && lo.Items.size() == 17 && lo.Selection.W == 420.0f && lo.Items[0].W == 116.0f,
			"720p shows words on all 5 object properties beside all 12 order buttons");
		check_no_overlap(lo, 3396.0f, "720p combined properties + orders bar never overlaps");
	}

	// 1280x1024 (design_w = 2259 u): words drop first so full 72 u signs & 420 u selection stay intact!
	{
		EditorBarLayout const lo = Layout_Editor_Bar(2259.0f, combined);
		Check(!lo.ShowWords && lo.Items.size() == 17 && lo.Selection.W == 420.0f
			&& lo.Items[0].W == 72.0f && lo.Items[5].W == 72.0f,
			"1280x1024 drops words first keeping 72 u signs and 420 u selection well");
		check_no_overlap(lo, 2259.0f, "1280x1024 combined properties + orders bar never overlaps");
	}

	// Tiberium brush (5 sizes + density) and Start positions (8 plates 1..8) layouts.
	std::vector<BarOption> tib_opts;
	for (int sz : {1, 2, 3, 5, 7}) {
		tib_opts.push_back({std::to_string(sz), BarSign::NONE, BarKind::NUMBER, "[ / ]", "", "", sz == 3, true, 0, BarAction::TIB_BRUSH_SIZE, sz});
	}
	tib_opts.push_back({"Medium", BarSign::DENSITY, BarKind::BUTTON, "D", "Density", "", false, true, 1, BarAction::TIB_DENSITY, 1});
	for (float dw : {3396.0f, 2259.0f}) {
		EditorBarLayout const lo = Layout_Editor_Bar(dw, Editor_Bar_Item_Specs(tib_opts));
		Check(lo.ShowWords && lo.Items.size() == 6 && lo.Groups.size() == 4, "Tiberium bar fits with words");
		check_no_overlap(lo, dw, "Tiberium bar never overlaps");
	}

	std::vector<BarOption> start_opts;
	for (int i = 0; i < 8; ++i) {
		start_opts.push_back({std::to_string(i + 1), BarSign::NONE, BarKind::NUMBER, "", "", "", i == 0, true, 0, BarAction::START_NUMBER, i});
	}
	for (float dw : {3396.0f, 2259.0f}) {
		EditorBarLayout const lo = Layout_Editor_Bar(dw, Editor_Bar_Item_Specs(start_opts));
		Check(lo.ShowWords && lo.Items.size() == 8 && lo.Groups.size() == 3, "Starts 1..8 plates fit cleanly");
		check_no_overlap(lo, dw, "Starts 1..8 bar never overlaps");
	}
}


void Find_List_Rules()
{
	// 1. Matching: partial name, multi-word any order, case ignored, internal ID, whitespace-only query.
	Check(!Has_Search_Query("") && !Has_Search_Query("   \t\n "), "empty or whitespace-only query is inactive");
	Check(Has_Search_Query("power") && Has_Search_Query("  a  "), "non-empty query is active");
	Check(Search_Matches("GDI Power Plant", "GAPOWR", "power"), "partial name matches");
	Check(Search_Matches("GDI Power Plant", "GAPOWR", "PLANT gdi"), "multi-word any order, case ignored");
	Check(Search_Matches("GDI Power Plant", "GAPOWR", "gapowr"), "internal ID matches case-insensitively");
	Check(Search_Matches("GDI Power Plant", "GAPOWR", "gdi gapowr"), "mixed name and internal ID words match");
	Check(Search_Matches("Titan", "MMCH", "mMcH"), "vehicle ID matches");
	Check(!Search_Matches("GDI Power Plant", "GAPOWR", "power nod"), "unmatched extra word rejects entry");
	Check(!Search_Matches("Titan", "MMCH", "zzz"), "non-matching word rejects entry");

	// 2. Grouping: open tab first, then all remaining tabs in sidebar order.
	{
		auto const ord0 = Search_Tab_Order(STRUCTURES_TAB);
		Check(ord0 == std::array<int, 6>{0, 1, 2, 3, 4, 5}, "open tab 0 keeps natural order 0..5");
		auto const ord3 = Search_Tab_Order(VEHICLE_TAB);
		Check(ord3 == std::array<int, 6>{3, 0, 1, 2, 4, 5}, "open tab 3 puts Vehicles first, then 0,1,2,4,5");
		auto const ord5 = Search_Tab_Order(FEATURES_TAB);
		Check(ord5 == std::array<int, 6>{5, 0, 1, 2, 3, 4}, "open tab 5 puts Features first, then 0..4");
	}

	// 3. Layout at 1280x720, 1920x1080, and 3840x2160 (4K): costs zero card rows, sits cleanly between cards and pager.
	for (float grid_top : {796.0f, 834.0f, 886.0f}) {
		EditorSidebarStripLayout const lo = Layout_Editor_Sidebar_Strip(grid_top);
		Check(lo.CardRows == (grid_top <= 834.0f ? 9 : 8), "search strip costs zero card rows");
		Check(lo.ListRows >= 25 && lo.ListRows <= 28, "list view holds ~3 rows per card height (25..28 rows)");
		Check(lo.Search.X == 30.0f && lo.Search.Y == 2020.0f && lo.Search.H == 64.0f, "search field occupies unused strip");
		Check(lo.Search.Y > lo.GridBottom && lo.Search.Y + lo.Search.H < lo.Pager.Y,
			"search strip has clearance below cards and above pager");
		Check(lo.Clear.X >= lo.Search.X && lo.Clear.X + lo.Clear.W == lo.Search.X + lo.Search.W,
			"clear button sits inside right edge of search field");
		Check(lo.ViewToggle.X > lo.Search.X + lo.Search.W
			&& lo.ViewToggle.X + lo.ViewToggle.W == SidebarCatalogMetrics::LEFT + SidebarCatalogMetrics::INNER,
			"list toggle sits beside search field inside sidebar inner rails");
		for (int display_h : {720, 1080, 2160}) {
			BarBox const s_px = Scale_Sidebar_Box(lo.Search, display_h);
			BarBox const c_px = Scale_Sidebar_Box(lo.Clear, display_h);
			BarBox const t_px = Scale_Sidebar_Box(lo.ViewToggle, display_h);
			BarBox const p_px = Scale_Sidebar_Box(lo.Pager, display_h);
			float const row_px = SidebarCatalogMetrics::LIST_ROW_H * (float(display_h) / SidebarCatalogMetrics::DESIGN_H);
			Check(s_px.W >= 100.0f && s_px.H >= 20.0f && c_px.W >= 14.0f && t_px.W >= 20.0f && t_px.H >= 20.0f
				&& s_px.Y + s_px.H < p_px.Y && s_px.X + s_px.W < t_px.X && row_px >= 13.5f,
				"scaled search, clear, toggle, pager and list row fit cleanly at 720p/1080p/4K");
		}
	}

	// 4. Paging: zero matches, single page, multi-page cards & list, no orphaned headings, no overflow.
	{
		float const avail_h = SidebarCatalogMetrics::GRID_BOTTOM - 834.0f;	// 1170u (2 side/kind rows)
		auto const empty_pages = Paginate_Search_Results({}, avail_h, false);
		Check(empty_pages.size() == 1 && empty_pages[0].Items.empty() && empty_pages[0].Headings.empty(),
			"no-match search yields 1 empty page");

		std::vector<SearchGroupSpec> const groups = {
			{VEHICLE_TAB, 0, 10},
			{STRUCTURES_TAB, 10, 25},
			{FEATURES_TAB, 35, 14},
		};
		for (bool list_mode : {false, true}) {
			auto const pages = Paginate_Search_Results(groups, avail_h, list_mode);
			Check(pages.size() >= 2, "multi-group results paginate across multiple pages");
			int total_items = 0;
			int expected_idx = 0;
			bool bounds_ok = true;
			bool headings_ok = true;
			for (SearchPageLayout const & pg : pages) {
				if (pg.Items.empty()) bounds_ok = false;
				for (SearchHeadingSlot const & h : pg.Headings) {
					if (h.Y < 0.0f || h.Y + h.H > avail_h + 0.001f) bounds_ok = false;
					bool has_item_under = false;
					for (SearchItemSlot const & it : pg.Items) {
						if (it.Tab == h.Tab && it.Y >= h.Y + h.H) {
							has_item_under = true;
							break;
						}
					}
					if (!has_item_under) headings_ok = false;
				}
				for (SearchItemSlot const & it : pg.Items) {
					if (it.ItemIndex != expected_idx++) bounds_ok = false;
					if (it.Y < 0.0f || it.Y + it.H > avail_h + 0.001f) bounds_ok = false;
					if (list_mode && it.Col != 0) bounds_ok = false;
					if (!list_mode && (it.Col < 0 || it.Col >= 3)) bounds_ok = false;
					++total_items;
				}
			}
			Check(total_items == 49 && bounds_ok && headings_ok,
				"paginated search results preserve order, stay in bounds, and never orphan a heading");
		}
	}

	// 5. Look-alike detection: shared name AND picture only.
	{
		std::vector<LookAlikeKey> const entries = {
			{"Dam", "IMG:0x1"},
			{"Civilian Silo", "STEM:SILOICON"},
			{"Civilian Silo", "STEM:SILOICON"},
			{"Civilian Silo", "STEM:SILOICON"},
			{"Civilian Silo", "STEM:SILOICON"},
			{"Mobile Construction Vehicle", "STEM:MCVICON"},
			{"Mobile Construction Vehicle", "STEM:NMCVICON"},
			{"Urban Housing", "IMG:0x2"},
			{"Urban Housing", "IMG:0x3"},
			{"Processing Platform", "STEM:PROCICON"},
			{"processing platform", "stem:procicon"},
		};
		std::vector<bool> const flags = Find_Look_Alikes(entries);
		Check(flags.size() == entries.size()
			&& !flags[0]
			&& flags[1] && flags[2] && flags[3] && flags[4]
			&& !flags[5] && !flags[6]
			&& !flags[7] && !flags[8]
			&& flags[9] && flags[10],
			"look-alike check flags only entries sharing both name and picture");
	}

	// 6. Permissions for VIEW_TOGGLE / SEARCH / SEARCH_CLEAR.
	{
		Timeline time;
		time.Keep(Point::START, 0);
		for (Action a : {Action::VIEW_TOGGLE, Action::SEARCH, Action::SEARCH_CLEAR}) {
			Check(Allowed(a, Mode::EDIT, time, false) && Allowed(a, Mode::FINISHED, time, false)
				&& !Allowed(a, Mode::RUN, time, false) && !Allowed(a, Mode::OFF, time, false),
				"search and list toggle allowed while held or finished, never while running");
			Check(!Repeats(a), "search and list toggle do not double-click repeat");
		}
	}
}

}


int main()
{
	Sessions();
	Controls();
	Moments();
	Buttons();
	Permissions();
	Unit_Diffs();
	Session_Rules();
	Ground_Rules();
	Editor_Bar_Rules();
	Object_UI_Rules();
	Find_List_Rules();
	return Failures > 0 ? 1 : 0;
}
