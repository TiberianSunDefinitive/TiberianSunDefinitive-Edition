/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "zonemode.h"

#include "_map.h"
#include "_rules.h"
#include "aircraft.h"
#include "building.h"
#include "ccini.h"
#include "ccrand.h"
#include "cell.h"
#include "dbgprint.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "map.h"
#include "msglist.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "startdelivery.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "vox.h"
#include "warhead.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

using namespace ShrinkZone;

namespace
{
	char const * const SECTION = "ShrinkingZone";
	constexpr int HOUSE_SLOTS = 32;

	struct ConfigSlot
	{
		bool Loaded = false;
		int Mode = -1;
		Config Value;
	};
	ConfigSlot Cfg;

	struct Entry
	{
		int Key;
		int Out;
		int Rec;
	};

	// Match state: saved, and in the sync check.
	State Zone;
	std::vector<Entry> Table;				// Sorted by key; only objects that are or were outside.
	int LastInside[HOUSE_SLOTS] = {};		// Frame each house last had an object inside the zone.
	int AnchorZone = -1;					// The movement zone the first units stand on.
	bool Decided = false;					// One team is left; the zone stops.

	// Display only, rebuilt every frame from the state above.
	int OwnShortest = -1;
	int AnyShortest = -1;
	int NoticeLeft = -1;					// Frames left to the shrink at the last look, for the countdown calls.
	int NoticeStage = -1;
	bool WasExposed = false;

	void Load_Section(CCINIClass const & ini, Config & c)
	{
		c.Enabled = ini.Get_Bool(SECTION, "ShrinkingZone", false);
		c.Preset = ini.Get_Bool(SECTION, "Preset", c.Preset);
		c.Phases = ini.Get_Int(SECTION, "Phases", c.Phases);
		c.Recovery = ini.Get_Int(SECTION, "RecoverySeconds", c.Recovery);
		c.MinRadius = ini.Get_Int(SECTION, "MinRadius", c.MinRadius);
		c.MinLand = ini.Get_Int(SECTION, "MinLand", c.MinLand);
		ini.Get_String(SECTION, "Warhead", c.Warhead, c.Warhead, sizeof(c.Warhead));
		Clamp(c);

		// Each list starts at a stage and repeats its last value to the collapse.
		auto list = [&](char const * key, int * dest, int first, int last) {
			char text[256];
			ini.Get_String(SECTION, key, "", text, sizeof(text));
			int values[MAX_PHASES + 2];
			int const count = Parse_List(text, values, MAX_PHASES + 1);
			for (int i = 0; i < count && first + i <= last; i++) {
				dest[first + i] = values[i];
			}
			for (int i = first + count; count > 0 && i <= last; i++) {
				dest[i] = values[count - 1];
			}
		};
		c.Wait[0] = ini.Get_Int(SECTION, "FirstWait", c.Wait[0]);
		list("Wait", c.Wait, 1, c.Phases);
		list("Shrink", c.Shrink, 0, c.Phases);
		list("Size", c.Size, 0, c.Phases - 1);
		list("Kill", c.Kill, 0, c.Phases);
		list("Damage", c.Damage, 0, c.Phases);
		Clamp(c);
	}

	Config const & Settings(void)
	{
		int const mode = Session.Options.GameMode;
		if (!Cfg.Loaded || Cfg.Mode != mode) {
			Cfg.Loaded = true;
			Cfg.Mode = mode;
			Cfg.Value = Config();
			CCINIClass ini;
			GameModes::Rules_Overlay(ini);
			Load_Section(ini, Cfg.Value);
		}
		return(Cfg.Value);
	}

	bool Mode_Plays_Zone(GameModeType const & mode)
	{
		return(mode.SoleSurvivor && mode.RespawnSeconds == 0);
	}

	bool Takes_Part(HouseClass const * house)
	{
		return(house != NULL && !house->IsObserver && !house->IsDefeated && !house->Class->IsMultiplayPassive);
	}

	bool Same_Team(HouseClass const * a, HouseClass const * b)
	{
		return(a == b || (a->Is_Ally(b) && b->Is_Ally(a)));
	}

	int Team_Of(HouseClass const * house)
	{
		int team = house->HeapID;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * other = Houses[index];
			if (Takes_Part(other) && Same_Team(house, other) && other->HeapID < team) {
				team = other->HeapID;
			}
		}
		return(team);
	}

	void Say(char const * text)
	{
		char buffer[128];
		std::snprintf(buffer, sizeof(buffer), "%s", text);
		Session.Messages.Add_Message(NULL, 0, buffer, PlayerPtr != NULL ? PlayerPtr->Scheme : 0,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	int Key_Of(TechnoClass const * object)
	{
		return((int)((object->Fetch_RTTI() << 24) | (object->Fetch_ID() & 0x00FFFFFF)));
	}

	Entry const * Find_Entry(int key)
	{
		auto at = std::lower_bound(Table.begin(), Table.end(), key, [](Entry const & e, int k) { return(e.Key < k); });
		return(at != Table.end() && at->Key == key ? &*at : NULL);
	}

	int Cell_Zone_Of(Cell const & cell)
	{
		return(Map.Get_Cell_Zone(cell, MZONE_NORMAL));
	}

	// Does the circle keep its centre on playable ground and hold enough of the starting ground?
	bool Holds_Land(Circle const & circle, Config const & c)
	{
		if (circle.R <= 0) {
			return(true);
		}
		if (circle.X < 0 || circle.Y < 0) {
			return(false);
		}
		Cell const center((short)(circle.X / LEPTONS_PER_CELL), (short)(circle.Y / LEPTONS_PER_CELL));
		if (!Map.In_Radar(center) || !Map.In_Playable_Radar(center)) {
			return(false);
		}
		if (AnchorZone < 0 || c.MinLand <= 0) {
			return(true);
		}
		int const x0 = std::max(0, (circle.X - circle.R) / LEPTONS_PER_CELL);
		int const x1 = std::min((int)MAP_CELL_W - 1, (circle.X + circle.R) / LEPTONS_PER_CELL);
		int const y0 = std::max(0, (circle.Y - circle.R) / LEPTONS_PER_CELL);
		int const y1 = std::min((int)MAP_CELL_H - 1, (circle.Y + circle.R) / LEPTONS_PER_CELL);
		int found = 0;
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				if (!Contains(circle, x * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2, y * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2)) continue;
				Cell const cell(x, y);
				if (!Map.In_Radar(cell) || !Map.In_Playable_Radar(cell)) continue;
				if (Cell_Zone_Of(cell) != AnchorZone) continue;
				if (++found >= c.MinLand) {
					return(true);
				}
			}
		}
		return(false);
	}

	// The closest cell of the starting ground to the middle of the zone, searched ring by ring.
	bool Nearest_Land(Circle const & cur, int & out_x, int & out_y)
	{
		int const cx = cur.X / LEPTONS_PER_CELL;
		int const cy = cur.Y / LEPTONS_PER_CELL;
		int const reach = cur.R / LEPTONS_PER_CELL;
		for (int ring = 0; ring <= reach; ring++) {
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
					Cell const cell(cx + dx, cy + dy);
					if (cell.X < 0 || cell.Y < 0 || cell.X >= MAP_CELL_W || cell.Y >= MAP_CELL_H) continue;
					if (!Map.In_Radar(cell) || !Map.In_Playable_Radar(cell) || Cell_Zone_Of(cell) != AnchorZone) continue;
					out_x = cell.X * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
					out_y = cell.Y * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
					return(true);
				}
			}
		}
		return(false);
	}

	// The next zone: the synchronised generator, at the frame the stage changes.
	Circle Pick_Zone(Circle const & cur, int phase)
	{
		Config const & c = Settings();
		int const radius = Target_Radius(c, cur, phase);
		Circle out;
		if (radius <= 0) {
			out.X = cur.X;
			out.Y = cur.Y;
			out.R = 0;
			return(out);
		}
		bool const ok = Pick_Next(cur, radius,
			[](int lo, int hi) { return(Random_Pick(lo, hi)); },
			[&](Circle const & candidate) { return(Holds_Land(candidate, c)); }, out, 32);
		if (!ok) {
			int x = cur.X;
			int y = cur.Y;
			if (Nearest_Land(cur, x, y)) {
				out.X = x;
				out.Y = y;
				std::int64_t const dx = std::int64_t(x) - cur.X;
				std::int64_t const dy = std::int64_t(y) - cur.Y;
				int const room = cur.R - (int)Isqrt(dx * dx + dy * dy);
				out.R = std::max(std::min(radius, room), 0);
			} else {
				out.X = cur.X;
				out.Y = cur.Y;
				out.R = radius;
			}
			DebugString("ShrinkZone: no zone with ground found for stage %d; centre fell back to %d,%d\n", phase, out.X, out.Y);
		}
		return(out);
	}

	template<class Fn>
	void For_Each_Techno(Fn && fn)
	{
		for (int index = 0; index < Units.Count(); index++) fn((TechnoClass *)Units[index]);
		for (int index = 0; index < Infantry.Count(); index++) fn((TechnoClass *)Infantry[index]);
		for (int index = 0; index < Aircraft.Count(); index++) fn((TechnoClass *)Aircraft[index]);
		for (int index = 0; index < Buildings.Count(); index++) fn((TechnoClass *)Buildings[index]);
	}

	void Start_Zone(void)
	{
		Config const & c = Settings();

		int players = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			if (Takes_Part(Houses[index])) players++;
		}

		Circle whole = Whole_Map(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
		int const size = std::min(Map.PlayRect.Width + Map.PlayRect.Height + 1, (int)MAP_CELL_W);
		for (int y = 0; y < size; y++) {
			for (int x = 0; x < size; x++) {
				Cell const cell((short)x, (short)y);
				if (Map.In_Radar(cell) && Map.In_Playable_Radar(cell)) {
					Include_Point(whole, x * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2, y * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2);
				}
			}
		}
		int const scale = c.Preset ? Time_Scale_Percent(whole.R / LEPTONS_PER_CELL, players) : 100;

		// The ground the match started on: the movement zone most starting units stand on, lowest number on a tie.
		std::map<int, int> counts;
		For_Each_Techno([&](TechnoClass * object) {
			if (object->IsInLimbo || object->Strength <= 0 || !Takes_Part(object->House) || StartDelivery::Is_Carrier(object)) return;
			int const zone = Cell_Zone_Of(object->Center_Coord().As_Cell());
			if (zone >= 0) counts[zone]++;
		});
		AnchorZone = -1;
		int best = 0;
		for (auto const & pair : counts) {
			if (pair.second > best) {
				best = pair.second;
				AnchorZone = pair.first;
			}
		}

		Table.clear();
		std::fill(std::begin(LastInside), std::end(LastInside), Frame);
		Decided = false;
		Start(c, Zone, Frame, whole, Session.DesiredFrameRate, scale, Pick_Zone);
		DebugString("ShrinkZone: started at frame %d, whole map radius %d cells, scale %d%%, %d players, ground zone %d\n", Frame, whole.R / LEPTONS_PER_CELL, scale, players, AnchorZone);

		Say("The safe zone is marked. It will shrink.");
	}

	void Note_Events(unsigned events, Config const & c)
	{
		if (events & EVENT_SHRINK_BEGAN) {
			Say(Zone.Phase >= c.Phases ? "Final collapse: the safe zone is closing." : "The safe zone is shrinking.");
		}
		if (events & EVENT_ANNOUNCED) {
			char text[96];
			std::snprintf(text, sizeof(text), "Phase %d of %d: the next safe zone is marked.", Zone.Phase + 1, c.Phases + 1);
			Say(text);
		}
		if (events & EVENT_DONE) {
			Say("The safe zone is gone.");
		}
	}

	// Countdown calls before the shrink, from the stock lines.
	void Countdown_Calls(Config const & c)
	{
		int const stage_id = Zone.Phase * 4 + Zone.Stage;
		int const left = Frames_Left(c, Zone, Frame);
		if (Zone.Stage == STAGE_WAIT && stage_id == NoticeStage && NoticeLeft >= 0 && PlayerPtr != NULL) {
			int const fps = Zone.FramesPerSecond;
			if (NoticeLeft > 30 * fps && left <= 30 * fps) {
				Say("Thirty seconds until the safe zone shrinks.");
				Speak(VOX_TIME_30_SEC);
			} else if (NoticeLeft > 10 * fps && left <= 10 * fps) {
				Say("Ten seconds until the safe zone shrinks.");
				Speak(VOX_TIME_10_SEC);
			}
		}
		NoticeStage = stage_id;
		NoticeLeft = left;
	}

	void Exposure_Pass(Config const & c)
	{
		struct Item
		{
			TechnoClass * Object;
			int Key;
			int Team;
			Entry State;
			bool Doomed;
			int Damage;
		};
		static std::vector<Item> items;
		items.clear();

		int const kill_frames = Kill_Frames(c, Zone);
		int const recovery = Recovery_Frames(c, Zone);
		For_Each_Techno([&](TechnoClass * object) {
			if (object->IsInLimbo || object->Strength <= 0 || !Takes_Part(object->House) || StartDelivery::Is_Carrier(object)) return;
			Item item;
			item.Object = object;
			item.Key = Key_Of(object);
			item.Team = Team_Of(object->House);
			Entry const * old = Find_Entry(item.Key);
			Exposure e;
			if (old != NULL) {
				e.Out = old->Out;
				e.Rec = old->Rec;
			}
			Coord const where = object->Center_Coord();
			bool const outside = !Contains(Zone.Cur, where.X, where.Y);
			Exposure_Step(e, outside, recovery);
			if (!outside && object->House->HeapID >= 0 && object->House->HeapID < HOUSE_SLOTS) {
				LastInside[object->House->HeapID] = Frame;
			}
			item.State = { item.Key, e.Out, e.Rec };
			int const max_strength = std::max((int)object->Class_Of()->MaxStrength, 1);
			item.Damage = Damage_Amount(max_strength, c.Damage[std::clamp(Zone.Phase, 0, c.Phases)], e.Out, kill_frames, Zone.FramesPerSecond);
			item.Doomed = Is_Doomed(e, kill_frames) || (item.Damage > 0 && item.Damage >= object->Strength);
			items.push_back(item);
		});

		// Teams standing: one or none ends the zone's work.
		std::vector<Team> teams;
		for (Item const & item : items) {
			auto at = std::find_if(teams.begin(), teams.end(), [&](Team const & t) { return(t.Id == item.Team); });
			if (at == teams.end()) {
				Team team;
				team.Id = item.Team;
				team.LowestHouse = item.Object->House->HeapID;
				team.LastInside = 0;
				teams.push_back(team);
				at = teams.end() - 1;
			}
			at->LowestHouse = std::min(at->LowestHouse, (int)item.Object->House->HeapID);
			if (!item.Doomed) at->Survives = true;
		}
		if (teams.size() <= 1) {
			Decided = true;
			return;
		}
		for (Team & team : teams) {
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass const * house = Houses[index];
				if (Takes_Part(house) && house->HeapID < HOUSE_SLOTS && Team_Of(house) == team.Id) {
					team.LastInside = std::max(team.LastInside, LastInside[house->HeapID]);
				}
			}
		}

		// The last teams standing would all die this frame: one of them keeps its objects.
		int const winner = Tie_Winner(teams);
		if (winner >= 0) {
			for (Item & item : items) {
				if (item.Team == teams[winner].Id) {
					item.Doomed = false;
					item.Damage = 0;
					item.State.Out = std::min(item.State.Out, kill_frames - 1);
				}
			}
			Decided = true;
		}

		// The new table, and the display's numbers.
		Table.clear();
		OwnShortest = -1;
		AnyShortest = -1;
		int const own_team = (PlayerPtr != NULL && !PlayerPtr->IsObserver) ? Team_Of(PlayerPtr) : -2;
		for (Item const & item : items) {
			if (item.State.Out > 0 || item.State.Rec > 0) {
				Table.push_back(item.State);
			}
			Exposure e;
			e.Out = item.State.Out;
			int const seconds = Seconds_Left(e, kill_frames, Zone.FramesPerSecond);
			if (seconds > 0) {
				if (AnyShortest < 0 || seconds < AnyShortest) AnyShortest = seconds;
				if (item.Team == own_team && (OwnShortest < 0 || seconds < OwnShortest)) OwnShortest = seconds;
			}
		}
		std::sort(Table.begin(), Table.end(), [](Entry const & a, Entry const & b) { return(a.Key < b.Key); });

		// Damage and destruction come last, once everything above is decided.
		WarheadTypeClass const * warhead = WarheadTypeClass::From_Name(c.Warhead);
		if (warhead == NULL) warhead = Rule->C4Warhead;
		bool lost_own = false;
		for (Item const & item : items) {
			TechnoClass * object = item.Object;
			if (Technos.ID(object) < 0 || !object->IsActive || object->IsInLimbo || object->Strength <= 0) {
				continue;
			}
			if (item.Doomed) {
				int amount = object->Strength * 4 + 10;
				if (object->House == PlayerPtr) lost_own = true;
				object->Take_Damage(amount, 0, warhead, NULL, true, true);
			} else if (item.Damage > 0) {
				int amount = item.Damage;
				object->Take_Damage(amount, 0, warhead, NULL, true, true);
			}
		}
		if (lost_own) {
			Say("A unit was lost outside the safe zone.");
			Speak(VOX_UNIT_LOST);
		}

		bool const exposed = OwnShortest > 0;
		if (exposed && !WasExposed && PlayerPtr != NULL && !PlayerPtr->IsObserver) {
			char text[96];
			std::snprintf(text, sizeof(text), "You are outside the safe zone: %d seconds left.", OwnShortest);
			Say(text);
		}
		WasExposed = exposed;
	}
}


bool ZoneMode::Is_Active(void)
{
	if (Scen == NULL || Session.Type == GAME_NORMAL || !Session.Options.ShrinkingZone) {
		return(false);
	}
	return(Mode_Plays_Zone(GameModes::Active()) && Settings().Enabled);
}


bool ZoneMode::Offered(int mode)
{
	static std::map<int, bool> known;
	auto at = known.find(mode);
	if (at != known.end()) {
		return(at->second);
	}
	bool offered = false;
	if (mode >= 0 && mode < GameModes::Count() && Mode_Plays_Zone(GameModes::At(mode))) {
		CCINIClass ini;
		if (GameModes::Rules_Overlay(mode, ini)) {
			offered = ini.Get_Bool(SECTION, "ShrinkingZone", false);
		}
	}
	known[mode] = offered;
	return(offered);
}


void ZoneMode::Reset(void)
{
	Cfg = ConfigSlot();
	Zone = State();
	Table.clear();
	std::fill(std::begin(LastInside), std::end(LastInside), 0);
	AnchorZone = -1;
	Decided = false;
	OwnShortest = AnyShortest = -1;
	NoticeLeft = NoticeStage = -1;
	WasExposed = false;
}


void ZoneMode::AI(void)
{
	if (!Is_Active() || Frame < 1) {
		return;
	}
	Config const & c = Settings();
	if (!Zone.Started) {
		Start_Zone();
		return;
	}
	unsigned const events = Step(c, Zone, Frame, Pick_Zone);
	Note_Events(events, c);
	Countdown_Calls(c);
	if (!Decided) {
		Exposure_Pass(c);
	}
}


void ZoneMode::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Shrinking_Zone) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	if (stream.Is_Loading()) {
		Cfg = ConfigSlot();
	}
	stream.Serialize(Zone.Started);
	stream.Serialize(Zone.FramesPerSecond);
	stream.Serialize(Zone.ScalePercent);
	stream.Serialize(Zone.Stage);
	stream.Serialize(Zone.Phase);
	stream.Serialize(Zone.StageStart);
	for (Circle * circle : { &Zone.Whole, &Zone.Cur, &Zone.From, &Zone.Next }) {
		stream.Serialize(circle->X);
		stream.Serialize(circle->Y);
		stream.Serialize(circle->R);
	}
	stream.Serialize(AnchorZone);
	stream.Serialize(Decided);
	for (int & frame : LastInside) {
		stream.Serialize(frame);
	}
	int count = (int)Table.size();
	stream.Serialize(count);
	if (stream.Is_Loading()) {
		if (count < 0 || count > 4096) {
			stream.Fail();
			Reset();
			return;
		}
		Table.assign((size_t)count, Entry{ 0, 0, 0 });
	}
	for (Entry & entry : Table) {
		stream.Serialize(entry.Key);
		stream.Serialize(entry.Out);
		stream.Serialize(entry.Rec);
	}
	if (stream.Is_Loading()) {
		OwnShortest = AnyShortest = -1;
		NoticeLeft = NoticeStage = -1;
		WasExposed = false;
	}
}


unsigned ZoneMode::CRC(void)
{
	if (!Is_Active()) {
		return(0);
	}
	unsigned hash = 2166136261u;
	auto mix = [&](int value) { hash ^= (unsigned)value; hash *= 16777619u; hash ^= hash >> 15; };
	mix(Zone.Started);
	mix(Zone.Stage);
	mix(Zone.Phase);
	mix(Zone.StageStart);
	mix(Zone.FramesPerSecond);
	mix(Zone.ScalePercent);
	for (Circle const * circle : { &Zone.Whole, &Zone.Cur, &Zone.From, &Zone.Next }) {
		mix(circle->X);
		mix(circle->Y);
		mix(circle->R);
	}
	mix(AnchorZone);
	mix(Decided);
	for (int frame : LastInside) mix(frame);
	for (Entry const & entry : Table) {
		mix(entry.Key);
		mix(entry.Out);
		mix(entry.Rec);
	}
	return(hash);
}


unsigned ZoneMode::Config_Digest(void)
{
	if (Scen == NULL || Session.Type == GAME_NORMAL || !Mode_Plays_Zone(GameModes::Active())) {
		return(0);
	}
	return(Digest(Settings()) ^ (Session.Options.ShrinkingZone ? 0x5A5A5A5Au : 0u));
}


bool ZoneMode::Crate_Allowed(Cell const & cell)
{
	if (!Is_Active() || !Zone.Started) {
		return(true);
	}
	Coord const where = cell.As_Coord();
	return(Contains(Zone.Stage == STAGE_DONE ? Zone.Cur : Zone.Next, where.X, where.Y));
}


bool ZoneMode::Cell_Is_Safe(Cell const & cell)
{
	return(Crate_Allowed(cell));
}


bool ZoneMode::Steer(FootClass * foot)
{
	if (!Is_Active() || !Zone.Started || Decided || Zone.Stage == STAGE_DONE || foot->IsInLimbo) {
		return(false);
	}
	Circle const & target = Zone.Next;
	Coord const where = foot->Center_Coord();
	if (target.R <= 0 || Contains(target, where.X, where.Y)) {
		return(false);
	}
	// While the next zone is only announced the units set off one after another; once it moves, all at once.
	if (Zone.Stage == STAGE_WAIT && Frame - Zone.StageStart < (int)(foot->Fetch_ID() % 8) * (Zone.FramesPerSecond / 2)) {
		return(false);
	}
	std::int64_t const dx = std::int64_t(where.X) - target.X;
	std::int64_t const dy = std::int64_t(where.Y) - target.Y;
	std::int64_t const length = std::max<std::int64_t>(Isqrt(dx * dx + dy * dy), 1);
	std::int64_t const stop = std::int64_t(target.R) * 6 / 10;
	Cell dest = Coord(int(target.X + dx * stop / length), int(target.Y + dy * stop / length)).As_Cell();
	Cell const near_cell = Map.Nearby_Location(dest, foot->Techno_Type_Class()->Speed);
	if (near_cell != CELL_NONE) {
		dest = near_cell;
	}
	foot->Assign_Target(NULL);
	foot->Assign_Destination(&Map[dest]);
	foot->Assign_Mission(MISSION_MOVE);
	return(true);
}


bool ZoneMode::Status(StatusType & status)
{
	if (!Is_Active() || !Zone.Started) {
		return(false);
	}
	Config const & c = Settings();
	status.Started = true;
	status.Stage = Zone.Stage;
	status.Phase = std::min(Zone.Phase + 1, c.Phases + 1);
	status.Phases = c.Phases + 1;
	status.Collapse = Zone.Phase >= c.Phases;
	status.Decided = Decided;
	status.Cur = Zone.Cur;
	status.Next = Zone.Next;
	status.HasNext = Zone.Stage != STAGE_DONE;
	status.FramesPerSecond = Zone.FramesPerSecond;
	status.SecondsLeft = (Frames_Left(c, Zone, Frame) + Zone.FramesPerSecond - 1) / Zone.FramesPerSecond;
	status.OwnShortest = OwnShortest;
	status.AnyShortest = AnyShortest;
	status.Frame = Frame;
	return(true);
}


bool ZoneMode::Exposed_Seconds(TechnoClass const * object, int & seconds)
{
	if (Table.empty() || !Is_Active() || !Zone.Started) {
		return(false);
	}
	Entry const * entry = Find_Entry(Key_Of(object));
	if (entry == NULL || entry->Out <= 0) {
		return(false);
	}
	Exposure e;
	e.Out = entry->Out;
	seconds = Seconds_Left(e, Kill_Frames(Settings(), Zone), Zone.FramesPerSecond);
	return(seconds > 0);
}
