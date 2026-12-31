// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace LivePlay {

struct SessionCheck {
	bool LocalSolo;
	bool Tour;
	bool Launched;
	bool Recording;
	bool Playback;
	bool Loading;
	bool Observing;

	constexpr bool Allowed() const
	{
		return LocalSolo && !Tour && !Launched && !Recording && !Playback && !Loading && !Observing;
	}
};


enum class Mode { OFF, EDIT, RUN, STEP, FINISHED };


struct Transport {
	Mode State = Mode::OFF;
	bool PauseRequested = false;

	constexpr bool Active() const {return State != Mode::OFF;}
	constexpr bool Editing() const {return State == Mode::EDIT || State == Mode::FINISHED;}
	constexpr bool Running() const {return State == Mode::RUN;}

	constexpr void Start(bool requested, SessionCheck check)
	{
		State = requested && check.Allowed() ? Mode::EDIT : Mode::OFF;
		PauseRequested = false;
	}

	constexpr void Advance(bool single)
	{
		if (State == Mode::EDIT) State = single ? Mode::STEP : Mode::RUN;
	}

	constexpr void Request_Pause()
	{
		if (Running()) PauseRequested = true;
	}

	// A click during input or presentation can only pause between two complete simulation ticks.
	constexpr void Boundary(bool finished)
	{
		if (!Active()) return;
		if (finished) State = Mode::FINISHED;
		else if (State == Mode::STEP || PauseRequested) State = Mode::EDIT;
		PauseRequested = false;
	}
};


// The two moments a battle can go back to. A mark never takes the place of the starting setup.
enum class Point { START, MARK };


struct Timeline {
	int Kept[2] = {-1, -1};			// The frame each moment was kept at, -1 while there is none.
	Point At = Point::START;		// The moment the battle stands on, until a tick runs.
	bool Standing = true;
	bool Changed = false;			// Something was changed on the mark, which does not hold it.

	constexpr int Frame(Point point) const {return Kept[int(point)];}
	constexpr bool Stands_On(Point point) const {return Standing && !Changed && At == point;}
	constexpr bool Can_Return(Point point) const {return Frame(point) >= 0 && !Stands_On(point);}

	constexpr void Stand(Point point)
	{
		At = point;
		Standing = true;
		Changed = false;
	}

	constexpr void Leave() {Standing = Changed = false;}

	// What is changed on the starting setup becomes part of it. A mark stays as it was made, and leads back to that.
	constexpr void Change()
	{
		if (Stands_On(Point::MARK)) Changed = true;
	}

	// Marking the starting setup makes a copy of it; the battle still stands on the start.
	constexpr void Keep(Point point, int frame)
	{
		Kept[int(point)] = frame;
		if (!Stands_On(Point::START)) Stand(point);
	}
};


// What the next click on the battlefield does while time is held. ORDERS leaves it to the game.
enum class Tool { ORDERS, PLACE, MOVE, COPY, REMOVE, PICK, GROUND, FEATURE };


inline constexpr int STRUCTURES_TAB = 0;
inline constexpr int DEFENCES_TAB = 1;
inline constexpr int INFANTRY_TAB = 2;
inline constexpr int VEHICLE_TAB = 3;
inline constexpr int GROUND_TAB = 4;
inline constexpr int FEATURES_TAB = 5;
inline constexpr int EDITOR_TAB_COUNT = 6;

enum class GroundKind { TILES, HEIGHT, CLIFFS, SHORES, ROADS, RAMPS, BRIDGES, TUNNELS, AREA, COUNT };
enum class FeatureKind { TREES, TIBERIUM, WALLS, OVERLAYS, SMUDGES, STARTS, COUNT };


constexpr int Cycle_Index(int current, int count, int delta)
{
	if (count <= 0) return 0;
	int const rem = (current + delta) % count;
	return rem < 0 ? rem + count : rem;
}


constexpr int Kind_Row_Count(int count)
{
	return count > 5 ? 2 : 1;
}


constexpr int Kind_Per_Row(int count)
{
	int const n = count < 1 ? 1 : count;
	int const rows = Kind_Row_Count(n);
	return rows == 1 ? n : (n + rows - 1) / rows;
}


enum class Action {
	NONE,

	// The bar over the battlefield, from left to right.
	RESET, RETURN, PLAY, STEP, BOOKMARK, SCRIPTING, SETTINGS, SAVE, SAVE_AS,

	// The sidebar while time is held. The last four say which one in the slot.
	MOVE, COPY, REMOVE, UNDO, TAB, SIDE, CARD, PAGE, REDO, VIEW_TOGGLE, SEARCH, SEARCH_CLEAR
};


struct Hit {
	Action Id = Action::NONE;
	int Slot = 0;		// The tab, the house, the card of the page shown, or one page back (-1) or on (1).

	constexpr bool operator==(Hit const &) const = default;
};


// Does every click on the button count? On any other the second half of a double click would only spoil the first: pause
// what Play has just started, or put away the tool just taken.
constexpr bool Repeats(Action id)
{
	return id == Action::STEP || id == Action::UNDO || id == Action::REDO || id == Action::PAGE;
}


// What can be done now. The bar, the sidebar and the keys all go by this.
constexpr bool Allowed(Action id, Mode mode, Timeline const & time, bool changed, bool has_file = true, bool ahead = false, bool redoable = false)
{
	bool const held = mode == Mode::EDIT || mode == Mode::STEP;
	switch (id) {
	case Action::NONE: return false;
	case Action::RESET: return mode != Mode::OFF && (time.Can_Return(Point::START) || ahead);
	case Action::RETURN: return mode != Mode::OFF && time.Can_Return(Point::MARK);
	case Action::PLAY:
	case Action::STEP:
	case Action::BOOKMARK: return held || mode == Mode::RUN;
	case Action::SCRIPTING:
	case Action::SETTINGS:
	case Action::SAVE:
	case Action::SAVE_AS: return has_file && (held || mode == Mode::FINISHED);
	case Action::UNDO: return held && changed;
	case Action::REDO: return held && redoable;
	case Action::TAB:
	case Action::SIDE:
	case Action::PAGE:
	case Action::VIEW_TOGGLE:
	case Action::SEARCH:
	case Action::SEARCH_CLEAR: return held || mode == Mode::FINISHED;	// Looking changes nothing.
	default: return held;
	}
}


constexpr bool Can_Edit_Ground(Mode mode, Timeline const & time, bool has_file)
{
	return (mode == Mode::EDIT || mode == Mode::STEP) && has_file && time.Stands_On(Point::START);
}


constexpr char const * Ground_Blocked_Reason(Mode mode, Timeline const & time, bool has_file)
{
	if (!has_file) return "A random map has no file.";
	if (mode == Mode::FINISHED) return "The battle is over.";
	if (mode == Mode::RUN) return "Pause time first.";
	if (!time.Stands_On(Point::START)) return "Reset first.";
	return "";
}


struct Box {
	int X, Y, W, H;

	constexpr bool Contains(int x, int y) const
	{
		return x >= X && x < X + W && y >= Y && y < Y + H;
	}
};


// The bar over the battlefield, in the units of the HUD (one pixel at 2160 lines). It is the same whether time is held or
// runs. The line below it speaks to the player.
struct Bar {
	static constexpr int WIDTH = 1650, HEIGHT = 84, LINE = 46;
	static constexpr int DIVIDER_X = 958;
	static constexpr Box STATE{10, 10, 214, 64};
	struct Button {
		Action Id;
		Box Area;
	};
	static constexpr Button BUTTONS[] = {
		{Action::RESET, {232, 10, 128, 64}}, {Action::RETURN, {368, 10, 150, 64}}, {Action::PLAY, {526, 10, 180, 64}},
		{Action::STEP, {714, 10, 104, 64}}, {Action::BOOKMARK, {826, 10, 120, 64}},
		{Action::SCRIPTING, {970, 10, 184, 64}}, {Action::SETTINGS, {1162, 10, 168, 64}},
		{Action::SAVE, {1338, 10, 120, 64}}, {Action::SAVE_AS, {1466, 10, 174, 64}}
	};

	static constexpr Action Pick(int x, int y)
	{
		for (Button const & button : BUTTONS) if (button.Area.Contains(x, y)) return button.Id;
		return Action::NONE;
	}

	static constexpr Box Of(Action id)
	{
		for (Button const & button : BUTTONS) if (button.Id == id) return button.Area;
		return {};
	}
};


enum class UnitKind { VEHICLE, INFANTRY };


// A unit standing on the battlefield, held as plain data so player edits survive a restart from map text.
struct UnitRecord {
	UnitKind Kind = UnitKind::VEHICLE;
	std::string Type;
	std::string House;
	int X = 0, Y = 0, Z = 0;
	int Facing = 0;
	bool OnBridge = false;

	bool operator==(UnitRecord const &) const = default;
};


struct UnitChanges {
	std::vector<UnitRecord> Removed;
	std::vector<UnitRecord> Added;
};


constexpr char Ascii_Lower(char ch)
{
	return ch >= 'A' && ch <= 'Z' ? char(ch - 'A' + 'a') : ch;
}


inline int Compare_NoCase(std::string_view a, std::string_view b)
{
	size_t const n = std::min(a.size(), b.size());
	for (size_t i = 0; i < n; ++i) {
		unsigned char const ca = static_cast<unsigned char>(Ascii_Lower(a[i]));
		unsigned char const cb = static_cast<unsigned char>(Ascii_Lower(b[i]));
		if (ca != cb) return ca < cb ? -1 : 1;
	}
	return a.size() < b.size() ? -1 : (a.size() > b.size() ? 1 : 0);
}


inline bool Same_Unit(UnitRecord const & a, UnitRecord const & b)
{
	return a.Kind == b.Kind && a.X == b.X && a.Y == b.Y && a.Z == b.Z && a.Facing == b.Facing && a.OnBridge == b.OnBridge
		&& Compare_NoCase(a.Type, b.Type) == 0 && Compare_NoCase(a.House, b.House) == 0;
}


inline bool Unit_Less(UnitRecord const & a, UnitRecord const & b)
{
	if (a.Kind != b.Kind) return a.Kind < b.Kind;
	if (int const cmp = Compare_NoCase(a.Type, b.Type); cmp != 0) return cmp < 0;
	if (int const cmp = Compare_NoCase(a.House, b.House); cmp != 0) return cmp < 0;
	if (a.X != b.X) return a.X < b.X;
	if (a.Y != b.Y) return a.Y < b.Y;
	if (a.Z != b.Z) return a.Z < b.Z;
	if (a.Facing != b.Facing) return a.Facing < b.Facing;
	return a.OnBridge < b.OnBridge;
}


// Multiset difference between the units after a load and the units standing now. Equal entries cancel one for one;
// the remainder keeps each list's own order.
inline UnitChanges Diff_Units(std::vector<UnitRecord> const & baseline, std::vector<UnitRecord> const & current)
{
	std::vector<size_t> base_ord(baseline.size()), cur_ord(current.size());
	for (size_t i = 0; i < baseline.size(); ++i) base_ord[i] = i;
	for (size_t i = 0; i < current.size(); ++i) cur_ord[i] = i;
	auto const by = [](std::vector<UnitRecord> const & list) {
		return [&list](size_t a, size_t b) {
			if (Unit_Less(list[a], list[b])) return true;
			if (Unit_Less(list[b], list[a])) return false;
			return a < b;
		};
	};
	std::sort(base_ord.begin(), base_ord.end(), by(baseline));
	std::sort(cur_ord.begin(), cur_ord.end(), by(current));

	std::vector<bool> removed(baseline.size(), false);
	std::vector<bool> added(current.size(), false);
	size_t i = 0, j = 0;
	while (i < base_ord.size() && j < cur_ord.size()) {
		UnitRecord const & a = baseline[base_ord[i]];
		UnitRecord const & b = current[cur_ord[j]];
		if (Unit_Less(a, b)) {
			removed[base_ord[i++]] = true;
		} else if (Unit_Less(b, a)) {
			added[cur_ord[j++]] = true;
		} else {
			++i;
			++j;
		}
	}
	while (i < base_ord.size()) removed[base_ord[i++]] = true;
	while (j < cur_ord.size()) added[cur_ord[j++]] = true;

	UnitChanges changes;
	for (size_t k = 0; k < baseline.size(); ++k) if (removed[k]) changes.Removed.push_back(baseline[k]);
	for (size_t k = 0; k < current.size(); ++k) if (added[k]) changes.Added.push_back(current[k]);
	return changes;
}


// Keeps only the units whose type and house still exist after a restart, counting any that were left out.
template<typename HasType, typename HasHouse>
inline std::vector<UnitRecord> Filter_Units(std::vector<UnitRecord> const & units, HasType has_type, HasHouse has_house, int & skipped)
{
	std::vector<UnitRecord> kept;
	kept.reserve(units.size());
	for (UnitRecord const & unit : units) {
		if (has_type(unit.Kind, unit.Type) && has_house(unit.House)) kept.push_back(unit);
		else ++skipped;
	}
	return kept;
}


inline std::string Restart_Summary(int skipped)
{
	if (skipped <= 0) return "";
	if (skipped == 1) return "1 unit could not be placed.";
	return std::to_string(skipped) + " units could not be placed.";
}


inline bool Same_Path_NoCase(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		char const ca = a[i] == '/' ? '\\' : Ascii_Lower(a[i]);
		char const cb = b[i] == '/' ? '\\' : Ascii_Lower(b[i]);
		if (ca != cb) return false;
	}
	return true;
}


// Prefills the Save As field: the map's name, with " 2" behind it for a stock map, fitting within max_bytes.
inline std::string Default_Save_Title(std::string_view current_name, bool is_own, size_t max_bytes = 43)
{
	size_t first = 0;
	while (first < current_name.size() && (current_name[first] == ' ' || current_name[first] == '\t'
		|| current_name[first] == '\r' || current_name[first] == '\n')) ++first;
	size_t last = current_name.size();
	while (last > first && (current_name[last - 1] == ' ' || current_name[last - 1] == '\t'
		|| current_name[last - 1] == '\r' || current_name[last - 1] == '\n')) --last;
	if (first == last) return "";

	std::string_view const trimmed = current_name.substr(first, last - first);
	size_t const budget = (!is_own && max_bytes >= 2) ? max_bytes - 2 : max_bytes;
	size_t cut = std::min(trimmed.size(), budget);
	while (cut > 0 && cut < trimmed.size() && (static_cast<unsigned char>(trimmed[cut]) & 0xC0u) == 0x80u) --cut;
	while (cut > 0 && trimmed[cut - 1] == ' ') --cut;
	std::string out(trimmed.substr(0, cut));
	if (!is_own) out += " 2";
	return out;
}


inline char const * Save_Notice()
{
	return "Saved.";
}


struct ObjectKey {
	std::string_view Section;
	std::string_view Type;
	std::string_view House;
	int X = -1, Y = -1;
	int Spot = -1;		// Where in the cell a soldier stands, -1 for all others.
};


// Matches a live battlefield object with its entry in the map file by section, type and cell, preferring the same house,
// then the same spot in the cell.
inline int Match_Object_Index(std::vector<ObjectKey> const & items, std::string_view section, std::string_view type,
	int x, int y, std::string_view house = {}, int spot = -1)
{
	int best = -1, found = -1;
	for (int i = 0; i < int(items.size()); ++i) {
		ObjectKey const & item = items[size_t(i)];
		if (item.X != x || item.Y != y) continue;
		if (Compare_NoCase(item.Section, section) != 0 || Compare_NoCase(item.Type, type) != 0) continue;
		int const fit = (!house.empty() && Compare_NoCase(item.House, house) == 0 ? 2 : 0) + (item.Spot == spot ? 1 : 0);
		if (fit > best) {
			best = fit;
			found = i;
		}
	}
	return found;
}


struct FieldSpan {
	size_t Start = 0, End = 0;
};


inline std::vector<FieldSpan> Split_Comma_Fields(std::string_view text)
{
	std::vector<FieldSpan> out;
	size_t pos = 0;
	for (;;) {
		size_t const comma = text.find(',', pos);
		if (comma == std::string_view::npos) {
			out.push_back({pos, text.size()});
			break;
		}
		out.push_back({pos, comma});
		pos = comma + 1;
	}
	return out;
}


inline bool Parse_Int_Field(std::string_view sv, int & out)
{
	size_t i = 0;
	while (i < sv.size() && (sv[i] == ' ' || sv[i] == '\t')) ++i;
	if (i >= sv.size()) return false;
	bool neg = false;
	if (sv[i] == '-' || sv[i] == '+') {
		neg = sv[i] == '-';
		++i;
	}
	if (i >= sv.size() || sv[i] < '0' || sv[i] > '9') return false;
	long long acc = 0;
	while (i < sv.size() && sv[i] >= '0' && sv[i] <= '9') {
		acc = acc * 10 + (sv[i] - '0');
		if (acc > 2000000000LL) return false;
		++i;
	}
	out = static_cast<int>(neg ? -acc : acc);
	return true;
}


// Extracts cell coordinates from a map file object entry ([Units], [Infantry], [Aircraft], [Structures], [Terrain], [Smudge]).
inline bool Parse_Area_Entry(std::string_view section, std::string_view key, std::string_view value, bool two_cell, int & out_x, int & out_y)
{
	if (Compare_NoCase(section, "Terrain") == 0) {
		size_t a = 0, b = value.size();
		while (a < b && (value[a] == ' ' || value[a] == '\t')) ++a;
		while (b > a && (value[b - 1] == ' ' || value[b - 1] == '\t')) --b;
		std::string_view const trimmed = value.substr(a, b - a);
		if (trimmed.empty() || Compare_NoCase(trimmed, "None") == 0) return false;
		int encoded = 0;
		if (!Parse_Int_Field(key, encoded) || encoded < 0) return false;
		int const stride = two_cell ? 1000 : 128;
		out_x = encoded % stride;
		out_y = encoded / stride;
		return true;
	}
	std::vector<FieldSpan> const fields = Split_Comma_Fields(value);
	if (Compare_NoCase(section, "Smudge") == 0) {
		if (fields.size() < 3) return false;
		return Parse_Int_Field(value.substr(fields[1].Start, fields[1].End - fields[1].Start), out_x)
			&& Parse_Int_Field(value.substr(fields[2].Start, fields[2].End - fields[2].Start), out_y);
	}
	if (Compare_NoCase(section, "Units") == 0 || Compare_NoCase(section, "Infantry") == 0
		|| Compare_NoCase(section, "Aircraft") == 0 || Compare_NoCase(section, "Structures") == 0) {
		if (two_cell) {
			if (fields.size() < 5) return false;
			return Parse_Int_Field(value.substr(fields[3].Start, fields[3].End - fields[3].Start), out_x)
				&& Parse_Int_Field(value.substr(fields[4].Start, fields[4].End - fields[4].Start), out_y);
		}
		if (fields.size() < 4) return false;
		int encoded = 0;
		if (!Parse_Int_Field(value.substr(fields[3].Start, fields[3].End - fields[3].Start), encoded) || encoded < 0) return false;
		out_x = encoded % 128;
		out_y = encoded / 128;
		return true;
	}
	return false;
}


// Rewrites an object entry's cell coordinates to (nx, ny) for area paste, clearing [Units] Follows links to -1.
inline std::string Shift_Area_Value(std::string_view section, std::string_view value, int nx, int ny, bool two_cell)
{
	if (Compare_NoCase(section, "Terrain") == 0) return std::string(value);
	std::vector<FieldSpan> const fields = Split_Comma_Fields(value);
	struct Patch { size_t Start, End; std::string Text; };
	std::vector<Patch> patches;
	if (Compare_NoCase(section, "Smudge") == 0) {
		if (fields.size() < 3) return std::string(value);
		patches.push_back({fields[1].Start, fields[1].End, std::to_string(nx)});
		patches.push_back({fields[2].Start, fields[2].End, std::to_string(ny)});
	} else {
		if (two_cell) {
			if (fields.size() < 5) return std::string(value);
			patches.push_back({fields[3].Start, fields[3].End, std::to_string(nx)});
			patches.push_back({fields[4].Start, fields[4].End, std::to_string(ny)});
		} else {
			if (fields.size() < 4) return std::string(value);
			patches.push_back({fields[3].Start, fields[3].End, std::to_string(ny * 128 + nx)});
		}
		if (Compare_NoCase(section, "Units") == 0) {
			size_t const follows_slot = two_cell ? 11u : 10u;
			int follows = -1;
			if (fields.size() > follows_slot
				&& Parse_Int_Field(value.substr(fields[follows_slot].Start, fields[follows_slot].End - fields[follows_slot].Start), follows)
				&& follows >= 0) {
				patches.push_back({fields[follows_slot].Start, fields[follows_slot].End, "-1"});
			}
		}
	}
	std::string out;
	out.reserve(value.size() + 16);
	size_t cursor = 0;
	for (Patch const & p : patches) {
		out.append(value.substr(cursor, p.Start - cursor));
		out.append(p.Text);
		cursor = p.End;
	}
	out.append(value.substr(cursor));
	return out;
}


// Picks the next unused integer key strictly above existing numeric keys in a section.
inline std::string Next_Free_Object_Key(std::vector<std::string> const & existing_keys, int & next_hint)
{
	int best = next_hint;
	for (std::string const & k : existing_keys) {
		int num = -1;
		if (Parse_Int_Field(k, num) && num >= best) best = num + 1;
	}
	for (;;) {
		std::string cand = std::to_string(best++);
		bool clash = false;
		for (std::string const & k : existing_keys) {
			if (Compare_NoCase(k, cand) == 0) {
				clash = true;
				break;
			}
		}
		if (!clash) {
			next_hint = best;
			return cand;
		}
	}
}


// Formats a [Structures] entry (used for repair huts placed by bridge plans).
inline std::string Format_Structure_Value(std::string_view house, std::string_view type, int x, int y, bool two_cell)
{
	std::string out;
	out.reserve(80);
	out.append(house);
	out.push_back(',');
	out.append(type);
	out.append(",256,");
	if (two_cell) {
		out.append(std::to_string(x));
		out.push_back(',');
		out.append(std::to_string(y));
	} else {
		out.append(std::to_string(y * 128 + x));
	}
	out.append(",0,None,0,0,1,0,0,None,None,None,0,0");
	return out;
}


// Editor bottom-bar option data (shared by ground tools, feature tools, placement options, and selected-object properties).
enum class BarSign : std::uint8_t {
	NONE,
	FILL,
	PIECE,
	FLIP,
	VARIANT,
	FORM,
	HUTS,
	BOTH_WAYS,
	ONE_WAY,
	RAISE,
	LOWER,
	SIDE,
	FACING,
	HEALTH,
	RANK,
	MORE,
	DENSITY,
	BASE_PLAN
};


enum class BarKind : std::uint8_t { BUTTON, NUMBER };


enum class BarAction : std::uint8_t {
	NONE,
	BRUSH_SIZE,
	TILE_FILL,
	TILE_PIECE,
	FLIP_SIDE,
	FILL_INSIDE,
	EDGE_VARIANT,
	RAMP_FORM,
	BRIDGE_HUTS,
	TUNNEL_ONE_WAY,
	PASTE_HEIGHT,
	OBJ_SIDE,
	OBJ_FACING,
	OBJ_HEALTH,
	OBJ_RANK,
	OBJ_MORE,
	TIB_BRUSH_SIZE,
	TIB_DENSITY,
	START_NUMBER,
	BASE_PLAN
};


constexpr int Step_Health_Value(int health) noexcept
{
	if (health > 224) return 192;		// 100% -> 75%
	if (health > 160) return 128;		// 75% -> 50%
	if (health > 96) return 64;			// 50% -> 25%
	return 256;							// 25% -> 100%
}


inline std::string Format_Health_Percent(int health)
{
	int const pct = std::clamp((health * 100 + 128) / 256, 1, 100);
	return std::to_string(pct) + "%";
}


struct BarOption {
	std::string Word;
	BarSign Sign = BarSign::NONE;
	BarKind Kind = BarKind::BUTTON;
	std::string Key;
	std::string TipTitle;
	std::string TipBody;
	bool Active = false;
	bool Enabled = true;
	int Group = 0;
	BarAction Action = BarAction::NONE;
	int Value = 0;

	bool operator==(BarOption const &) const = default;
};


// Plain-English ground name for CellClass::Land_Type() (land.hh:17-34).
constexpr char const * Ground_Kind_Name(int land_type, bool bridge = false) noexcept
{
	if (bridge) return "Bridge";
	switch (land_type) {
	case 0: return "Clear";
	case 1: return "Road";
	case 2: return "Water";
	case 3: return "Rock";
	case 4: return "Wall";
	case 5: return "Tiberium";
	case 6: return "Beach";
	case 7: return "Rough";
	case 8: return "Ice";
	case 9: return "Railroad";
	case 10: return "Tunnel";
	case 11: return "Weeds";
	default: return "Ground";
	}
}


inline std::string Format_Cell_Label(int x, int y)
{
	return "Cell " + std::to_string(x) + ", " + std::to_string(y);
}


struct BarBox {
	float X = 0.0f, Y = 0.0f, W = 0.0f, H = 0.0f;

	constexpr bool Contains(float x, float y) const noexcept
	{
		return W > 0.0f && H > 0.0f && x >= X && x < X + W && y >= Y && y < Y + H;
	}
};


struct EditorBarItemSpec {
	BarKind Kind = BarKind::BUTTON;
	int Group = 0;
	bool Joined = false;
	float PrefW = 116.0f;
	float CompactW = 72.0f;
	float MinW = 48.0f;
};


struct EditorBarLayout {
	BarBox Options;
	BarBox Selection;
	std::vector<BarBox> Items;
	std::vector<std::pair<float, float>> Groups;
	bool ShowWords = true;
	float Gap = 40.0f;
};


inline std::vector<EditorBarItemSpec> Editor_Bar_Item_Specs(std::vector<BarOption> const & options)
{
	std::vector<EditorBarItemSpec> out;
	out.reserve(options.size());
	for (BarOption const & opt : options) {
		if (opt.Kind == BarKind::NUMBER) {
			out.push_back({BarKind::NUMBER, opt.Group, false, 56.0f, 48.0f, 36.0f});
		} else {
			out.push_back({BarKind::BUTTON, opt.Group, false, 116.0f, 72.0f, 48.0f});
		}
	}
	return out;
}


// Lays out the editor bottom bar in HUD design units (2160 lines): Options gear, Selection well, then active
// tool options or working unit order buttons. When room is short, words drop first while signs stay full size.
inline EditorBarLayout Layout_Editor_Bar(float design_w, std::vector<EditorBarItemSpec> const & items)
{
	constexpr float TOP = 12.0f;
	constexpr float HIGH = 72.0f;
	constexpr float MARGIN = 24.0f;
	constexpr float OPT_W = 72.0f;
	constexpr float SEL_FULL = 420.0f;
	constexpr float SEL_MIN = 220.0f;
	constexpr float GAP_FULL = 40.0f;
	constexpr float GAP_MIN = 16.0f;
	constexpr float BTN_GAP = 8.0f;
	constexpr float NUM_GAP = 6.0f;

	int group_gaps = 1;
	float inner_gaps = 0.0f;
	float sum_pref = 0.0f;
	float sum_compact = 0.0f;
	if (!items.empty()) {
		++group_gaps;
		for (size_t i = 0; i < items.size(); ++i) {
			sum_pref += items[i].PrefW;
			sum_compact += items[i].CompactW;
			if (i == 0) continue;
			if (items[i].Group != items[i - 1].Group) {
				++group_gaps;
			} else if (!items[i].Joined) {
				bool const both_num = items[i].Kind == BarKind::NUMBER && items[i - 1].Kind == BarKind::NUMBER;
				inner_gaps += both_num ? NUM_GAP : BTN_GAP;
			}
		}
	}

	bool show_words = true;
	float gap = GAP_FULL;
	float sel_w = SEL_FULL;
	float cur_btn_gap = BTN_GAP;
	float cur_num_gap = NUM_GAP;
	float item_scale = 1.0f;

	float const need_full = MARGIN + OPT_W + SEL_FULL + float(group_gaps) * GAP_FULL + inner_gaps + sum_pref + MARGIN;
	if (need_full > design_w) {
		show_words = false;
		float const need_compact = MARGIN + OPT_W + SEL_FULL + float(group_gaps) * GAP_FULL + inner_gaps + sum_compact + MARGIN;
		if (need_compact > design_w) {
			float const excess = need_compact - design_w;
			gap = std::max(GAP_MIN, std::floor(GAP_FULL - excess / float(group_gaps)));
			float rem = (MARGIN + OPT_W + SEL_FULL + float(group_gaps) * gap + inner_gaps + sum_compact + MARGIN) - design_w;
			if (rem > 0.0f) {
				sel_w = std::max(SEL_MIN, std::floor(SEL_FULL - rem));
				rem = (MARGIN + OPT_W + sel_w + float(group_gaps) * gap + inner_gaps + sum_compact + MARGIN) - design_w;
			}
			if (rem > 0.0f && !items.empty() && sum_compact > 0.0f) {
				cur_btn_gap = 4.0f;
				cur_num_gap = 4.0f;
				float tight_inner = 0.0f;
				for (size_t i = 1; i < items.size(); ++i) {
					if (items[i].Group == items[i - 1].Group && !items[i].Joined) tight_inner += 4.0f;
				}
				float const avail = std::max(0.0f, design_w - 2.0f * MARGIN - OPT_W - sel_w - float(group_gaps) * gap - tight_inner);
				if (avail < sum_compact) {
					item_scale = avail / sum_compact;
				}
			}
		}
	}

	if (MARGIN + OPT_W + gap + sel_w + MARGIN > design_w) {
		sel_w = std::max(0.0f, std::floor(design_w - 2.0f * MARGIN - OPT_W - gap));
	}

	EditorBarLayout out;
	out.ShowWords = show_words;
	out.Gap = gap;
	out.Options = {MARGIN, TOP, OPT_W, HIGH};
	out.Groups.push_back({out.Options.X, out.Options.X + out.Options.W});

	float const sel_x = out.Options.X + out.Options.W + gap;
	out.Selection = {sel_x, TOP, sel_w, HIGH};
	if (sel_w > 0.0f) {
		out.Groups.push_back({out.Selection.X, out.Selection.X + out.Selection.W});
	}

	if (!items.empty()) {
		out.Items.reserve(items.size());
		float x = sel_x + sel_w + gap;
		float g_left = x;
		float last_right = x;
		for (size_t i = 0; i < items.size(); ++i) {
			if (i > 0) {
				if (items[i].Group != items[i - 1].Group) {
					out.Groups.push_back({g_left, last_right});
					x = last_right + gap;
					g_left = x;
				} else if (!items[i].Joined) {
					bool const both_num = items[i].Kind == BarKind::NUMBER && items[i - 1].Kind == BarKind::NUMBER;
					x = last_right + (both_num ? cur_num_gap : cur_btn_gap);
				} else {
					x = last_right;
				}
			}
			float w = show_words ? items[i].PrefW : items[i].CompactW;
			if (item_scale < 1.0f) {
				w = std::max(1.0f, std::floor(w * item_scale));
			}
			out.Items.push_back({x, TOP, w, HIGH});
			last_right = x + w;
		}
		out.Groups.push_back({g_left, last_right});
	}
	return out;
}


// Editor sidebar search, list view, paging, layout and look-alike rules (pure C++20).
inline bool Is_Search_Space(char ch) noexcept
{
	return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}


inline bool Has_Search_Query(std::string_view query) noexcept
{
	for (char ch : query) {
		if (!Is_Search_Space(ch)) return true;
	}
	return false;
}


inline std::string Lower_Ascii_Copy(std::string_view sv)
{
	std::string out(sv.size(), '\0');
	for (size_t i = 0; i < sv.size(); ++i) out[i] = Ascii_Lower(sv[i]);
	return out;
}


// Matches when every whitespace-separated word of 'query' appears in any order, case-insensitively,
// in either the display name or the internal ID.
inline bool Search_Matches(std::string_view name, std::string_view id, std::string_view query)
{
	if (!Has_Search_Query(query)) return true;
	std::string const q = Lower_Ascii_Copy(query);
	std::string const n = Lower_Ascii_Copy(name);
	std::string const k = Lower_Ascii_Copy(id);

	size_t pos = 0;
	while (pos < q.size()) {
		while (pos < q.size() && Is_Search_Space(q[pos])) ++pos;
		if (pos >= q.size()) break;
		size_t const start = pos;
		while (pos < q.size() && !Is_Search_Space(q[pos])) ++pos;
		std::string_view const tok(q.data() + start, pos - start);
		if (n.find(tok) == std::string::npos && k.find(tok) == std::string::npos) {
			return false;
		}
	}
	return true;
}


// Open tab first, then all remaining tabs in their sidebar order.
inline std::array<int, EDITOR_TAB_COUNT> Search_Tab_Order(int open_tab) noexcept
{
	std::array<int, EDITOR_TAB_COUNT> order{};
	int dst = 0;
	if (open_tab >= 0 && open_tab < EDITOR_TAB_COUNT) {
		order[dst++] = open_tab;
	}
	for (int t = 0; t < EDITOR_TAB_COUNT; ++t) {
		if (t == open_tab) continue;
		if (dst < EDITOR_TAB_COUNT) order[dst++] = t;
	}
	return order;
}


struct SidebarCatalogMetrics {
	static constexpr float DESIGN_W = 440.0f;
	static constexpr float DESIGN_H = 2160.0f;
	static constexpr float LEFT = 30.0f;
	static constexpr float INNER = 380.0f;
	static constexpr float GRID_BOTTOM = 2004.0f;
	static constexpr float STRIP_Y = 2020.0f;
	static constexpr float STRIP_H = 64.0f;
	static constexpr float STRIP_GAP = 6.0f;
	static constexpr float TOGGLE_W = 64.0f;
	static constexpr float SEARCH_W = INNER - TOGGLE_W - STRIP_GAP;	// 310.0f
	static constexpr float CLEAR_W = 44.0f;
	static constexpr float PAGER_Y = 2094.0f;
	static constexpr float PAGER_H = 48.0f;
	static constexpr float CARD_W = 124.0f;
	static constexpr float CARD_H = 124.0f;
	static constexpr float CARD_GAP = 6.0f;
	static constexpr float CARD_COL_GAP = 4.0f;
	static constexpr int CARD_COLS = 3;
	static constexpr float LIST_ROW_H = 42.0f;
	static constexpr float LIST_ROW_GAP = 2.0f;
	static constexpr float HEADING_H = 30.0f;
	static constexpr float HEADING_GAP = 4.0f;
	static constexpr float CARD_GROUP_GAP = 8.0f;
	static constexpr float LIST_GROUP_GAP = 6.0f;
};


struct EditorSidebarStripLayout {
	BarBox Search;
	BarBox Clear;
	BarBox ViewToggle;
	BarBox Pager;
	float GridTop = 0.0f;
	float GridBottom = SidebarCatalogMetrics::GRID_BOTTOM;
	int CardRows = 0;
	int ListRows = 0;
};


inline EditorSidebarStripLayout Layout_Editor_Sidebar_Strip(float grid_top) noexcept
{
	using M = SidebarCatalogMetrics;
	EditorSidebarStripLayout out;
	out.GridTop = grid_top;
	out.GridBottom = M::GRID_BOTTOM;
	out.Search = {M::LEFT, M::STRIP_Y, M::SEARCH_W, M::STRIP_H};
	out.Clear = {M::LEFT + M::SEARCH_W - M::CLEAR_W, M::STRIP_Y, M::CLEAR_W, M::STRIP_H};
	out.ViewToggle = {M::LEFT + M::SEARCH_W + M::STRIP_GAP, M::STRIP_Y, M::TOGGLE_W, M::STRIP_H};
	out.Pager = {M::LEFT, M::PAGER_Y, M::INNER, M::PAGER_H};
	float const avail = std::max(0.0f, M::GRID_BOTTOM - grid_top);
	out.CardRows = std::clamp(int(std::floor((avail + M::CARD_GAP) / (M::CARD_H + M::CARD_GAP))), 1, 16);
	out.ListRows = std::clamp(int(std::floor((avail + M::LIST_ROW_GAP) / (M::LIST_ROW_H + M::LIST_ROW_GAP))), 1, 48);
	return out;
}


inline BarBox Scale_Sidebar_Box(BarBox const & b, int display_height) noexcept
{
	float const s = float(display_height) / SidebarCatalogMetrics::DESIGN_H;
	return {b.X * s, b.Y * s, b.W * s, b.H * s};
}


struct SearchGroupSpec {
	int Tab = 0;
	int FirstItem = 0;
	int Count = 0;
};


struct SearchHeadingSlot {
	int Tab = 0;
	float Y = 0.0f;
	float H = 0.0f;
	bool Continued = false;

	bool operator==(SearchHeadingSlot const &) const = default;
};


struct SearchItemSlot {
	int ItemIndex = -1;
	int Tab = 0;
	int Col = 0;
	float Y = 0.0f;
	float H = 0.0f;

	bool operator==(SearchItemSlot const &) const = default;
};


struct SearchPageLayout {
	std::vector<SearchHeadingSlot> Headings;
	std::vector<SearchItemSlot> Items;
};


// Packs grouped search results into fixed-height pages without orphaned headings or vertical overflow.
inline std::vector<SearchPageLayout> Paginate_Search_Results(std::vector<SearchGroupSpec> const & groups,
	float avail_h, bool list_mode)
{
	using M = SidebarCatalogMetrics;
	std::vector<SearchPageLayout> pages;
	int const cols = list_mode ? 1 : M::CARD_COLS;
	float const item_h = list_mode ? M::LIST_ROW_H : M::CARD_H;
	float const row_gap = list_mode ? M::LIST_ROW_GAP : M::CARD_GAP;
	float const group_gap = list_mode ? M::LIST_GROUP_GAP : M::CARD_GROUP_GAP;
	float const head_h = M::HEADING_H;
	float const head_gap = M::HEADING_GAP;

	SearchPageLayout cur;
	float y = 0.0f;
	auto flush_page = [&]() {
		if (!cur.Items.empty() || !cur.Headings.empty()) {
			pages.push_back(std::move(cur));
			cur = {};
		}
		y = 0.0f;
	};

	for (SearchGroupSpec const & grp : groups) {
		if (grp.Count <= 0) continue;
		float const lead = (y > 0.0f) ? group_gap : 0.0f;
		// Never orphan a heading at the foot of a page: require room for heading + at least one row.
		if (y > 0.0f && y + lead + head_h + head_gap + item_h > avail_h + 0.001f) {
			flush_page();
		} else {
			y += lead;
		}
		cur.Headings.push_back({grp.Tab, y, head_h, false});
		y += head_h + head_gap;

		int placed = 0;
		while (placed < grp.Count) {
			if (!cur.Items.empty() && y + item_h > avail_h + 0.001f) {
				flush_page();
				cur.Headings.push_back({grp.Tab, y, head_h, true});
				y += head_h + head_gap;
			}
			int const take = std::min(cols, grp.Count - placed);
			for (int c = 0; c < take; ++c) {
				cur.Items.push_back({grp.FirstItem + placed + c, grp.Tab, c, y, item_h});
			}
			placed += take;
			y += item_h + row_gap;
		}
	}
	if (!cur.Items.empty() || !cur.Headings.empty() || pages.empty()) {
		pages.push_back(std::move(cur));
	}
	return pages;
}


struct LookAlikeKey {
	std::string Name;
	std::string Picture;
};


// Marks entries whose (Name, Picture) pair appears more than once on the same tab (case-insensitively).
inline std::vector<bool> Find_Look_Alikes(std::vector<LookAlikeKey> const & entries)
{
	std::unordered_map<std::string, int> counts;
	counts.reserve(entries.size());
	std::vector<std::string> keys;
	keys.reserve(entries.size());
	for (LookAlikeKey const & e : entries) {
		if (e.Name.empty() || e.Picture.empty()) {
			keys.emplace_back();
			continue;
		}
		std::string k = Lower_Ascii_Copy(e.Name);
		k.push_back('\x1F');
		k.append(Lower_Ascii_Copy(e.Picture));
		++counts[k];
		keys.push_back(std::move(k));
	}
	std::vector<bool> out(entries.size(), false);
	for (size_t i = 0; i < entries.size(); ++i) {
		if (!keys[i].empty() && counts[keys[i]] > 1) out[i] = true;
	}
	return out;
}

}
