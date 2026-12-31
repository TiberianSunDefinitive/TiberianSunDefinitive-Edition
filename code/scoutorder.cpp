/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "scoutorder.h"

#include "_map.h"
#include "_rtti.h"
#include "_rules.h"
#include "builtype.h"
#include "cell.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "event.h"
#include "font.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "hud.h"
#include "language/language.h"
#include "msglist.h"
#include "ordermode.h"
#include "queue.h"
#include "rules.h"
#include "scenario.h"
#include "scoutpick.h"
#include "session.h"
#include "target.h"
#include "techno.h"
#include "unit.h"
#include "unitchatter.h"
#include "unittype.h"
#include "voc.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
	using namespace ScoutPick;

	enum GoalType {
		GOAL_NONE,			// Needs a leg.
		GOAL_HIDDEN,		// A patch under the shroud.
		GOAL_STALE,			// A known patch the fog has hidden longest.
		GOAL_TOUR,			// A stop of the map tour.
	};

	struct ScoutUnitStruct
	{
		TargetClass Who;
		int Id;
		GoalType Goal;
		int Patch;
		int Stop;
		Cell Aim;					// The cell the goal stands for.
		Cell Sent;					// Where the last leg went.
		int SentFrame;				// -1 before the first leg.
		bool IsUnderway;			// Has the unit taken up the last leg?
		int TriedFrame;				// The last search that found nowhere to send it; -1 for none.
		int SinceFrame;				// The frame the order was given.
		int Earlier;				// Orders to the unit given in that frame before it, still to be passed over.
		bool IsNew;					// Not yet seen by Watch_Orders.
		Progress Toward;
		std::vector<Blocked> GivenUp;
	};

	// A leg sent but not yet passed from OutList to the event queue.
	struct ScoutPendingStruct
	{
		int Id;
		int Destination;
	};

	int const PATCHES_PER_FRAME = 64;
	int const SCOUTS_PER_FRAME = 8;
	int const LAG_FRAMES = 90;			// A leg not seen to start in this time is taken as started.

	TextPrintType const SCOUT_TEXT_STYLE = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);

	std::vector<ScoutUnitStruct> _Scouts;
	std::vector<ScoutPendingStruct> _Pending;
	Grid _Grid;
	int _HiddenCount = 0;
	bool _GridWhole = false;			// Has every patch been looked at since the grid was made?
	int _SweepAt = 0;
	Pacer _Pacer;
	int _LastFrame = -1;
	size_t _Turn = 0;
	std::vector<Point> _Tour;
	std::vector<unsigned char> _Crowd;


	bool Local_Player_May_Scout(void)
	{
		return(PlayerPtr != NULL && Scen != NULL && ScenarioActive && GameActive && !Debug_Map && !Session.Play
			&& !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated && !PlayerPtr->IsToLose && !PlayerPtr->IsToWin
			&& !PlayerWins && !PlayerLoses && Order_Modes_Available());
	}


	bool Fog_Of_War(void)
	{
		return(Scen != NULL && Scen->Special.IsFogOfWar);
	}


	TechnoClass * Selected_Techno(int index)
	{
		return(dynamic_cast<TechnoClass *>(CurrentObject[index]));
	}


	// Without the v2 HUD there is no lit button, so the order says so in the message list.
	void Notice(char const * text)
	{
		if (!Hud_Active() && PlayerPtr != NULL) {
			Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme, SCOUT_TEXT_STYLE, int(Rule->MessageDelay * TICKS_PER_MINUTE / 4));
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		}
	}


	ScoutUnitStruct * Find_Scout(int id)
	{
		for (ScoutUnitStruct & scout : _Scouts) {
			if (scout.Id == id) {
				return(&scout);
			}
		}
		return(NULL);
	}


	// The object an event from this player gives an order to, by ID, or -1 for none.
	int Event_Subject(EventClass const & event)
	{
		xTargetClass const * whom = NULL;
		switch (event.Type) {
			case EventClass::IDLE:
			case EventClass::DEPLOY:
			case EventClass::SCATTER:
			case EventClass::SELL:
			case EventClass::REPAIR:
				whom = &event.Data.Target.Whom;
				break;
			case EventClass::ARCHIVE:
			case EventClass::REVERSE_MOVE:
			case EventClass::CLIFF_JUMP:
				whom = &event.Data.NavCom.Whom;
				break;
			case EventClass::MEGAMISSION:
			case EventClass::MEGAMISSION_F:
				whom = &event.Data.MegaMission.Whom;
				break;
			default:
				return(-1);
		}
		if ((RTTIType)*whom != RTTI_ABSTRACT) {
			return(-1);
		}
		return((int)whom->Value());
	}


	// Takes the unit's legs still waiting in OutList back, so nothing of its scouting follows the order that ended it.
	void Withdraw_Legs(int id)
	{
		for (auto it = OutList.begin(); it != OutList.end();) {
			bool own = false;
			if (it->Type == EventClass::MEGAMISSION && it->Data.MegaMission.Mission == MISSION_MOVE && Event_Subject(*it) == id) {
				int const destination = it->Data.MegaMission.Destination.Encode();
				for (ScoutPendingStruct const & pending : _Pending) {
					if (pending.Id == id && pending.Destination == destination) {
						own = true;
						break;
					}
				}
			}
			it = own ? OutList.erase(it) : it + 1;
		}
		_Pending.erase(std::remove_if(_Pending.begin(), _Pending.end(), [id](ScoutPendingStruct const & pending) {return(pending.Id == id);}), _Pending.end());
	}


	void End_Scout(int id)
	{
		Withdraw_Legs(id);
		_Scouts.erase(std::remove_if(_Scouts.begin(), _Scouts.end(), [id](ScoutUnitStruct const & scout) {return(scout.Id == id);}), _Scouts.end());
	}


	/// <summary>
	/// Reads the orders this player has waiting to be sent. A scout's own legs are known by unit
	/// and destination; any other order given to a scout since it began ends its scouting.
	/// </summary>
	void Watch_Orders(void)
	{
		std::vector<bool> seen(_Pending.size(), false);
		std::vector<int> ended;
		for (EventClass & event : OutList) {
			int const id = Event_Subject(event);
			ScoutUnitStruct * const scout = (id < 0) ? NULL : Find_Scout(id);
			if (scout == NULL) {
				continue;
			}
			if (event.Type == EventClass::MEGAMISSION && event.Data.MegaMission.Mission == MISSION_MOVE) {
				int const destination = event.Data.MegaMission.Destination.Encode();
				bool own = false;
				for (size_t index = 0; index < _Pending.size(); index++) {
					if (!seen[index] && _Pending[index].Id == id && _Pending[index].Destination == destination) {
						seen[index] = true;
						own = true;
						break;
					}
				}
				if (own) {
					continue;
				}
			}

			// A network game holds orders in OutList for several frames, so one given before Scout may still be there.
			if (event.Frame < scout->SinceFrame || (event.Frame == scout->SinceFrame && !scout->IsNew)) {
				continue;
			}
			if (event.Frame == scout->SinceFrame && scout->Earlier > 0) {
				scout->Earlier--;
				continue;
			}
			ended.push_back(id);
		}
		for (ScoutUnitStruct & scout : _Scouts) {
			scout.IsNew = false;
			scout.Earlier = 0;
		}

		// Legs no longer in OutList have gone to the event queue.
		std::vector<ScoutPendingStruct> still;
		for (size_t index = 0; index < _Pending.size(); index++) {
			if (seen[index]) {
				still.push_back(_Pending[index]);
			}
		}
		_Pending.swap(still);

		for (int id : ended) {
			End_Scout(id);
		}
	}


	/// <summary>
	/// Looks at one patch through the local player's eyes: how much of it is still under the
	/// shroud, and, under fog of war, whether any of it is in sight now.
	/// </summary>
	void Sample_Patch(int patch)
	{
		if (patch < 0 || patch >= _Grid.Count()) {
			return;
		}
		bool const fog = Fog_Of_War();
		int const px = _Grid.X(patch) * PATCH_CELLS;
		int const py = _Grid.Y(patch) * PATCH_CELLS;
		int in_play = 0;
		int hidden = 0;
		bool seen = false;
		for (int oy = 1; oy < PATCH_CELLS; oy += 2) {
			for (int ox = 1; ox < PATCH_CELLS; ox += 2) {
				Cell const cell(px + ox, py + oy);
				if (cell.X >= MAP_CELL_W || cell.Y >= MAP_CELL_H || !Map.In_Local_Radar(cell)) {
					continue;
				}
				in_play++;
				Coord coord = cell.As_Coord();
				coord.Z = Map.Get_Height_GL(coord);
				if (Map.Is_Shrouded(coord)) {
					hidden++;
				} else if (fog && !Map.Is_Fogged(coord)) {
					seen = true;
				}
			}
		}
		PatchType const type = Classify(in_play, hidden);
		if (type == PATCH_HIDDEN && _Grid.Type[patch] != PATCH_HIDDEN) {
			_HiddenCount++;
		} else if (type != PATCH_HIDDEN && _Grid.Type[patch] == PATCH_HIDDEN) {
			_HiddenCount--;
		}
		_Grid.Type[patch] = (unsigned char)type;
		if (seen) {
			_Grid.SeenFrame[patch] = Frame;
		}
	}


	/// <summary>
	/// The map tour for a match without fog that has nothing left to uncover: the start
	/// positions (outside the campaign), the four far corners of the playable map and its
	/// middle, in order round the middle with the middle last.
	/// </summary>
	void Build_Tour(void)
	{
		_Tour.clear();
		std::vector<Point> stops;
		if (Session.Type != GAME_NORMAL) {
			for (WAYPOINT waypoint = 0; waypoint < 8; waypoint++) {
				if (Scen->Is_Valid_Waypoint(waypoint)) {
					Cell const cell = Scen->Get_Waypoint_Cell(waypoint);
					if (Map.In_Local_Radar(cell)) {
						stops.push_back(Point{cell.X, cell.Y});
					}
				}
			}
		}

		int corner[4] = {-1, -1, -1, -1};		// Least and most X+Y, least and most X-Y.
		long long sumx = 0;
		long long sumy = 0;
		int count = 0;
		for (int patch = 0; patch < _Grid.Count(); patch++) {
			if (_Grid.Type[patch] == PATCH_OFF) {
				continue;
			}
			int const x = _Grid.X(patch);
			int const y = _Grid.Y(patch);
			sumx += x;
			sumy += y;
			count++;
			auto better = [&](int slot, int value, bool most) {
				if (corner[slot] < 0) {
					return(true);
				}
				int const old = (slot < 2) ? _Grid.X(corner[slot]) + _Grid.Y(corner[slot]) : _Grid.X(corner[slot]) - _Grid.Y(corner[slot]);
				return(most ? value > old : value < old);
			};
			if (better(0, x + y, false)) corner[0] = patch;
			if (better(1, x + y, true)) corner[1] = patch;
			if (better(2, x - y, false)) corner[2] = patch;
			if (better(3, x - y, true)) corner[3] = patch;
		}
		if (count == 0) {
			return;
		}
		for (int slot = 0; slot < 4; slot++) {
			// One patch in from the corner, so that the stop is on the map rather than at its rim.
			int const x = _Grid.X(corner[slot]);
			int const y = _Grid.Y(corner[slot]);
			int const inx = (slot == 0) ? 1 : (slot == 1) ? -1 : (slot == 2) ? 1 : -1;
			int const iny = (slot == 0) ? 1 : (slot == 1) ? -1 : (slot == 2) ? -1 : 1;
			stops.push_back(Point{Center(std::clamp(x + inx, 0, _Grid.Width - 1)), Center(std::clamp(y + iny, 0, _Grid.Height - 1))});
		}

		Point const middle{Center((int)(sumx / count)), Center((int)(sumy / count))};
		std::vector<Point> kept;
		for (Point const & stop : stops) {
			bool crowded = Distance(stop.X - middle.X, stop.Y - middle.Y) < 2 * PATCH_CELLS;
			for (Point const & other : kept) {
				crowded = crowded || Distance(stop.X - other.X, stop.Y - other.Y) < 2 * PATCH_CELLS;
			}
			if (!crowded) {
				kept.push_back(stop);
			}
		}
		std::sort(kept.begin(), kept.end(), [&middle](Point const & a, Point const & b) {
			return(std::atan2((double)(a.Y - middle.Y), (double)(a.X - middle.X)) < std::atan2((double)(b.Y - middle.Y), (double)(b.X - middle.X)));
		});
		kept.push_back(middle);
		_Tour.swap(kept);
	}


	void Ensure_Grid(void)
	{
		int const span = std::clamp(Map.PlayRect.Width + Map.PlayRect.Height + 2, PATCH_CELLS, Map.Table_Side());
		int const side = (span + PATCH_CELLS - 1) / PATCH_CELLS;
		if (_Grid.Width != side || _Grid.Height != side) {
			_Grid.Resize(side, side);
			_HiddenCount = 0;
			_GridWhole = false;
			_SweepAt = 0;
			_Tour.clear();

			// Patch numbers and tour stops belong to the grid that was replaced.
			for (ScoutUnitStruct & scout : _Scouts) {
				scout.Goal = GOAL_NONE;
				scout.Patch = -1;
				scout.Stop = -1;
				scout.GivenUp.clear();
			}
		}
	}


	void Sweep(int count)
	{
		for (int step = 0; step < count && _Grid.Count() > 0; step++) {
			Sample_Patch(_SweepAt);
			if (++_SweepAt >= _Grid.Count()) {
				_SweepAt = 0;
				if (!_GridWhole) {
					_GridWhole = true;
					Build_Tour();
				}
			}
		}
	}


	/// <summary>
	/// The cell a leg toward aim actually goes to, as a click there would send the unit, or
	/// CELL_NONE. A unit that may not be sent into the shroud goes to the last cell on the way
	/// it may be sent to. With strict, a goal the unit can only come within two patches of is
	/// refused, as is any leg that ends where the unit already is.
	/// </summary>
	Cell Leg_Cell(FootClass * foot, Cell const & aim, Cell const & at, bool strict)
	{
		Cell to = foot->Move_Order(aim, false);
		if (to != CELL_NONE) {
			if (strict && Distance(to.X - aim.X, to.Y - aim.Y) > 2 * PATCH_CELLS) {
				return(CELL_NONE);
			}
		} else {
			int const dx = at.X - aim.X;
			int const dy = at.Y - aim.Y;
			int const steps = std::clamp(Distance(dx, dy) / 2, 1, 32);
			for (int step = 1; step <= steps && to == CELL_NONE; step++) {
				to = foot->Move_Order(Cell(aim.X + dx * step / steps, aim.Y + dy * step / steps), false);
			}
		}
		if (to == CELL_NONE || Distance(to.X - at.X, to.Y - at.Y) <= ARRIVE_CELLS) {
			return(CELL_NONE);
		}
		return(to);
	}


	/// <summary>
	/// Queues a leg exactly as a move click does, without the reply, the order sound or the
	/// destination flash.
	/// </summary>
	void Send_Leg(ScoutUnitStruct & scout, FootClass * foot, Cell const & to, Cell const & at)
	{
		// A null pointer, as Player_Assign_Mission passes, so that the event matches a move click's to the byte.
		AbstractClass const * const none = NULL;
		TargetClass target(none);
		TargetClass destination(&Map[to]);
		Queue_Mission(TargetClass(foot), MISSION_MOVE, target, destination);
		_Pending.push_back(ScoutPendingStruct{scout.Id, destination.Encode()});
		scout.Sent = to;
		scout.SentFrame = Frame;
		scout.IsUnderway = false;
		scout.Toward.Begin(Distance(scout.Aim.X - at.X, scout.Aim.Y - at.Y), Frame);
	}


	/// <summary>
	/// Picks the scout's next goal and sends the leg toward it: ground still under the shroud
	/// first, then under fog of war the ground unseen longest, else the next stop of the tour.
	/// Returns false if nothing could be sent.
	/// </summary>
	bool Choose(ScoutUnitStruct & scout, FootClass * foot, Cell const & at)
	{
		std::vector<int> claimed;
		std::vector<int> taken;
		for (ScoutUnitStruct const & other : _Scouts) {
			if (&other == &scout) {
				continue;
			}
			if (other.Goal == GOAL_HIDDEN || other.Goal == GOAL_STALE) {
				claimed.push_back(other.Patch);
			} else if (other.Goal == GOAL_TOUR) {
				taken.push_back(other.Stop);
			}
		}
		Stamp_Crowd(_Grid, claimed, _Crowd);

		for (int attempt = 0; attempt < 3; attempt++) {
			int const patch = Pick_Hidden(_Grid, _Crowd, scout.GivenUp, Frame, at.X, at.Y);
			if (patch < 0) {
				break;
			}
			Cell const aim(Center(_Grid.X(patch)), Center(_Grid.Y(patch)));
			Cell const to = Leg_Cell(foot, aim, at, true);
			if (to != CELL_NONE) {
				scout.Goal = GOAL_HIDDEN;
				scout.Patch = patch;
				scout.Aim = aim;
				Send_Leg(scout, foot, to, at);
				return(true);
			}
			Block(scout.GivenUp, patch, Frame);
		}

		if (Fog_Of_War()) {
			for (int attempt = 0; attempt < 3; attempt++) {
				int const patch = Pick_Stale(_Grid, _Crowd, scout.GivenUp, Frame, at.X, at.Y);
				if (patch < 0) {
					break;
				}
				Cell const aim(Center(_Grid.X(patch)), Center(_Grid.Y(patch)));
				Cell const to = Leg_Cell(foot, aim, at, false);
				if (to != CELL_NONE) {
					scout.Goal = GOAL_STALE;
					scout.Patch = patch;
					scout.Aim = aim;
					Send_Leg(scout, foot, to, at);
					return(true);
				}
				Block(scout.GivenUp, patch, Frame);
			}
		}

		int current = (scout.Goal == GOAL_TOUR) ? scout.Stop : -1;
		for (int attempt = 0; attempt < 3; attempt++) {
			int const stop = Tour_Pick(_Tour, at.X, at.Y, current, taken);
			if (stop < 0) {
				break;
			}
			Cell const aim(_Tour[stop].X, _Tour[stop].Y);
			Cell const to = Leg_Cell(foot, aim, at, false);
			scout.Goal = GOAL_TOUR;
			scout.Stop = stop;
			scout.Aim = aim;
			if (to != CELL_NONE) {
				Send_Leg(scout, foot, to, at);
				return(true);
			}
			current = stop;
		}
		return(false);
	}


	FootClass * Scout_Unit(ScoutUnitStruct const & scout)
	{
		TechnoClass * techno = scout.Who.As_Techno();
		if (techno == NULL || techno->ID != scout.Id || !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0 || techno->House != PlayerPtr || !techno->Is_Foot()) {
			return(NULL);
		}
		return(dynamic_cast<FootClass *>(techno));
	}


	/// <summary>
	/// Looks at one scout: has its leg started, has it arrived, uncovered its goal, stopped short
	/// or stalled? If it needs a new leg and may have one, sends it. Returns true if a goal search
	/// was spent on it.
	/// </summary>
	bool Look_At(ScoutUnitStruct & scout, FootClass * foot, bool may_search)
	{
		Cell const at = foot->Center_Coord().As_Cell();

		// A scout that cannot move for now (an EMP, say) waits, and its stall clock with it.
		if (!foot->Can_Player_Move()) {
			scout.Toward.Begin(Distance(scout.Aim.X - at.X, scout.Aim.Y - at.Y), Frame);
			return(false);
		}

		// The scout's own patch is looked at each time, so ground it passes counts as seen even between sweeps.
		if (at.X >= 0 && at.Y >= 0 && at.X / PATCH_CELLS < _Grid.Width && at.Y / PATCH_CELLS < _Grid.Height) {
			Sample_Patch((at.Y / PATCH_CELLS) * _Grid.Width + at.X / PATCH_CELLS);
		}
		if (scout.Goal != GOAL_NONE && !scout.IsUnderway) {
			bool const started = foot->NavCom == &Map[scout.Sent] || Distance(at.X - scout.Sent.X, at.Y - scout.Sent.Y) <= ARRIVE_CELLS || Frame - scout.SentFrame >= LAG_FRAMES || Frame < scout.SentFrame;
			if (!started) {
				return(false);
			}
			scout.IsUnderway = true;
			scout.Toward.Begin(Distance(scout.Aim.X - at.X, scout.Aim.Y - at.Y), Frame);
		}

		bool need = (scout.Goal == GOAL_NONE);
		if (!need) {
			int const to_aim = Distance(scout.Aim.X - at.X, scout.Aim.Y - at.Y);
			bool const arrived = Distance(scout.Sent.X - at.X, scout.Sent.Y - at.Y) <= ARRIVE_CELLS || to_aim <= ARRIVE_CELLS;
			bool const patch_goal = (scout.Goal == GOAL_HIDDEN || scout.Goal == GOAL_STALE);
			if (scout.Goal == GOAL_HIDDEN) {
				Sample_Patch(scout.Patch);
				need = (scout.Patch < 0 || scout.Patch >= _Grid.Count() || _Grid.Type[scout.Patch] != PATCH_HIDDEN);
			}
			if (arrived) {
				need = true;
			} else if (foot->NavCom == NULL || scout.Toward.Is_Stuck(to_aim, Frame)) {

				// Stopped short or stalled: the way there is shut, for now at least.
				if (patch_goal) {
					Block(scout.GivenUp, scout.Patch, Frame);
				}
				need = true;
			}
		}
		if (!need || !may_search || !Reaim_Due(scout.SentFrame, Frame) || !Reaim_Due(scout.TriedFrame, Frame) || _Pacer.Tokens <= 0) {
			return(false);
		}
		if (Choose(scout, foot, at)) {
			_Pacer.Take();
		} else {

			// A scout with nowhere to go is not searched for again every frame.
			scout.TriedFrame = Frame;
		}
		return(true);
	}


	class ScoutCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("ScoutOrder");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Scout");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_CONTROL)));
			}
			virtual char const * Get_Description(void) const {
				return("The selected units go exploring by themselves: each heads for the nearest ground you have not uncovered, the others spreading out elsewhere, and goes on to the next until nothing is left; then they keep watch on what you have not seen for longest, or tour the map. Harvesters, weed eaters and MCVs are left out. Any other order ends it. Pressed again while all of them scout, it stops them.");
			}

			virtual void Execute(void) const {
				int eligible = 0;
				int scouting = 0;
				Scout_Count(eligible, scouting);
				if (!Local_Player_May_Scout() || eligible == 0) {
					Sound_Effect(Rule->ScoldSound);
					return;
				}
				// Pressed again on a selection that already scouts, it stops them where they are.
				if (scouting == eligible) {
					Order_Mode_Clear();
					for (int index = 0; index < CurrentObject.Count(); index++) {
						TechnoClass * techno = Selected_Techno(index);
						if (techno != NULL && Scout_Is_Scouting(techno)) {
							End_Scout(techno->ID);
							OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::IDLE, TargetClass(techno)));
						}
					}
					Sound_Effect(Rule->StopSound);
					Notice("Scouting stopped.");
					return;
				}

				// The grid is swept whole here, as it is not kept up while nothing scouts.
				Ensure_Grid();
				Sweep(_Grid.Count());
				if (!Scout_Available()) {
					Sound_Effect(Rule->ScoldSound);
					Notice("Nothing to scout.");
					return;
				}
				Order_Mode_Clear();

				bool voiced = false;
				for (int index = 0; index < CurrentObject.Count(); index++) {
					TechnoClass * techno = Selected_Techno(index);
					if (!Scout_Can(techno) || Scout_Is_Scouting(techno)) {
						continue;
					}
					ScoutUnitStruct scout;
					scout.Who = TargetClass(techno);
					scout.Id = techno->ID;
					scout.Goal = GOAL_NONE;
					scout.Patch = -1;
					scout.Stop = -1;
					scout.Aim = techno->Center_Coord().As_Cell();
					scout.Sent = scout.Aim;
					scout.SentFrame = -1;
					scout.IsUnderway = true;
					scout.TriedFrame = -1;
					scout.SinceFrame = Frame;
					scout.Earlier = 0;
					for (EventClass const & event : OutList) {
						if (event.Frame == Frame && Event_Subject(event) == scout.Id) {
							scout.Earlier++;
						}
					}
					scout.IsNew = true;
					_Scouts.push_back(scout);
					if (!voiced) {
						UnitChatter::Note_Order(techno, MISSION_MOVE, NULL, NULL);
						techno->Response_Move();
						voiced = true;
					}
				}
				Notice("Scouting.");
			}
	};
}


CommandClass const * Scout_Create_Command(void)
{
	return(new ScoutCommandClass);
}


bool Scout_Can(TechnoClass const * techno)
{
	if (techno == NULL || !techno->Is_Foot() || techno->IsInLimbo || techno->House == NULL || techno->House != PlayerPtr) {
		return(false);
	}
	if (!techno->House->Is_Player_Control() || techno->IsALoaner || !techno->Can_Player_Move()) {
		return(false);
	}
	TechnoTypeClass const * type = techno->Techno_Type_Class();
	if (type == NULL || type->MaxSpeed <= 0) {
		return(false);
	}

	// An MCV would wander off with the base; deploying units that become other structures may scout.
	if (type->DeploysInto != NULL && type->DeploysInto->IsConstructionYard) {
		return(false);
	}
	UnitClass const * unit = dynamic_cast<UnitClass const *>(techno);
	return(unit == NULL || !(unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest));
}


bool Scout_Is_Scouting(TechnoClass const * techno)
{
	return(techno != NULL && techno->House == PlayerPtr && !techno->IsInLimbo && Find_Scout(techno->ID) != NULL);
}


void Scout_Count(int & eligible, int & scouting)
{
	eligible = 0;
	scouting = 0;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		TechnoClass const * techno = Selected_Techno(index);

		// A scout that cannot move for the moment (an EMP) still counts, so that it shows as scouting and can be stopped.
		if (Scout_Is_Scouting(techno)) {
			eligible++;
			scouting++;
		} else if (Scout_Can(techno)) {
			eligible++;
		}
	}
}


bool Scout_Available(void)
{
	if (!Order_Modes_Available()) {
		return(false);
	}

	// A campaign map shown whole without fog has nothing to find; the order would only tour it.
	return(!(Session.Type == GAME_NORMAL && !Fog_Of_War() && _GridWhole && _HiddenCount == 0));
}


void Scout_Order_AI(void)
{
	if (!_Scouts.empty()) {
		Watch_Orders();
	} else {
		_Pending.clear();
	}

	bool const may = Local_Player_May_Scout();
	if (!may) {
		_Scouts.clear();
		_Pending.clear();
	}
	if (!may || Frame == _LastFrame) {
		return;
	}
	_LastFrame = Frame;

	// The campaign check of Scout_Available needs the grid even before anything scouts.
	bool const campaign_check = (Session.Type == GAME_NORMAL && !Fog_Of_War());
	if (_Scouts.empty() && !campaign_check) {
		return;
	}
	Ensure_Grid();
	Sweep(PATCHES_PER_FRAME);
	if (_Scouts.empty() || Scen->IsInputLocked) {
		return;
	}
	_Pacer.Refill(Frame);

	for (size_t index = 0; index < _Scouts.size();) {
		if (Scout_Unit(_Scouts[index]) == NULL) {
			End_Scout(_Scouts[index].Id);
			continue;
		}
		index++;
	}

	int searches = 0;
	int const looks = std::min<int>(SCOUTS_PER_FRAME, (int)_Scouts.size());
	for (int look = 0; look < looks; look++) {
		_Turn = (_Turn + 1) % _Scouts.size();
		ScoutUnitStruct & scout = _Scouts[_Turn];
		FootClass * foot = Scout_Unit(scout);
		if (foot != NULL && Look_At(scout, foot, searches < DECISIONS_PER_FRAME)) {
			searches++;
		}
	}
}


void Scout_Order_Clear(void)
{
	_Scouts.clear();
	_Pending.clear();
	_Grid.Resize(0, 0);
	_HiddenCount = 0;
	_GridWhole = false;
	_SweepAt = 0;
	_Tour.clear();
	_Crowd.clear();
	_Pacer = Pacer();
	_LastFrame = -1;
	_Turn = 0;
}


std::function<void()> Scout_Order_Keep(void)
{
	return(Keep_State(_Scouts, _Pending, _Grid, _HiddenCount, _GridWhole, _SweepAt, _Pacer, _LastFrame, _Turn, _Tour));
}
