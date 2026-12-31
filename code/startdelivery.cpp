/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "startdelivery.h"

#include "_map.h"
#include "_rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "event.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "liveplay.h"
#include "house.h"
#include "houstype.h"
#include "ilocos.h"
#include "overtype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "starttimetable.h"
#include "super.h"
#include "suprtype.h"
#include "unit.h"
#include "unittype.h"
#include "vox.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <vector>

namespace
{
	char const * const SECTION = "StartDelivery";

	struct ConfigType
	{
		bool Enabled = false;
		char Transport[2][32] = {"DSHP", "MNTK"};	// GDI, Nod.
		StartTimetable::Timing Timing;
		int SurfaceFrames = 140;	// How long a tunnelling transport takes to come up and level out.
		int FlightCells = 14;		// How far out a flying one starts.
	};
	ConfigType Config;

	struct SeatType
	{
		int House = -1;
		int Seat = 0;
		int Id = 0;
		Cell Home = CELL_NONE;			// Where Create_Units put it, and where it drives to.
		int Mission = MISSION_GUARD;	// What it was doing there.
		Cell Goal = CELL_NONE;			// Where it had been sent from there (a computer in Land Rush).
		bool Out = false;
	};

	struct ShipType
	{
		int House = -1;
		Cell Landing = CELL_NONE;		// CELL_NONE when there is no room for one.
		int Id = 0;
		bool Sent = false;
	};

	// A transport that brings one respawned survivor (Sole Survivor).
	struct CarrierType
	{
		ShipType Ship;
		Cell Home = CELL_NONE;
		int Due = 0;					// The frame the survivor steps out.
		bool Out = false;
	};

	// Match state, saved.
	bool Active = false;
	int StartFrame = 0;
	int ReleaseAt = 0;
	int MostSeats = 0;
	int NextSeat = 0;
	StartTimetable::Timing Plan;	// The timing this match was planned with.
	std::vector<SeatType> Seats;
	std::vector<ShipType> Ships;
	std::vector<CarrierType> Carriers;

	int Now(void)
	{
		return((int)Frame - StartFrame);
	}

	FootClass * Find_Foot(int id)
	{
		for (int index = 0; index < Units.Count(); index++) {
			if (Units[index] != NULL && Units[index]->Fetch_ID() == id) return(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			if (Infantry[index] != NULL && Infantry[index]->Fetch_ID() == id) return(Infantry[index]);
		}
		for (int index = 0; index < Aircraft.Count(); index++) {
			if (Aircraft[index] != NULL && Aircraft[index]->Fetch_ID() == id) return(Aircraft[index]);
		}
		return(NULL);
	}

	TechnoTypeClass const * Transport_Type(HouseClass const * house)
	{
		char const * name = Config.Transport[house->ActLike == HOUSE_BAD ? 1 : 0];
		TechnoTypeClass const * type = NULL;
		AircraftType const craft = AircraftTypeClass::From_Name(name);
		if (craft != AIRCRAFT_NONE) {
			type = AircraftTypes[(int)craft];
		} else {
			UnitType const unit = UnitTypeClass::From_Name(name);
			if (unit != UNIT_NONE) type = UnitTypes[(int)unit];
		}
		// Only a support power's transport knows how to leave by itself and cannot be selected.
		return(type != NULL && SuperWeaponTypeClass::Is_Support_Aircraft(type) ? type : NULL);
	}

	void Mark_Reachable(Cell const & home, SpeedType speed, bool reachable[21][21], int & count)
	{
		for (int y = 0; y < 21; y++) {
			for (int x = 0; x < 21; x++) {
				reachable[y][x] = false;
			}
		}
		count = 0;
		if (!Map.In_Local_Radar(home)) {
			return;
		}
		static int const STEP[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
		int qx[441];
		int qy[441];
		int head = 0;
		int tail = 0;
		reachable[10][10] = true;
		qx[tail] = 0;
		qy[tail] = 0;
		tail++;
		count = 1;
		while (head < tail) {
			int const cx = qx[head];
			int const cy = qy[head];
			head++;
			Cell const cur(home.X + cx, home.Y + cy);
			int const h0 = Map[cur].Height;
			for (auto const & s : STEP) {
				int const nx = cx + s[0];
				int const ny = cy + s[1];
				if (nx < -10 || nx > 10 || ny < -10 || ny > 10 || reachable[ny + 10][nx + 10]) continue;
				Cell const next(home.X + nx, home.Y + ny);
				if (!Map.In_Local_Radar(next)) continue;
				CellClass & ncell = Map[next];
				if (ncell.Is_Tile_Cliff() || abs((int)ncell.Height - h0) > 1 || !ncell.Is_Clear_To_Move(speed, true, true)) continue;
				reachable[ny + 10][nx + 10] = true;
				qx[tail] = nx;
				qy[tail] = ny;
				tail++;
				count++;
			}
		}
	}

	/*
	 * Where a house's transport sets down: level, open, unpaved ground reachable from home, preferring spots
	 * whose rear hatch opens directly toward home. One rule for both kinds of transport.
	 */
	Cell Find_Landing(Cell const & home)
	{
		bool reachable[21][21];
		int reached = 0;
		Mark_Reachable(home, SPEED_TRACK, reachable, reached);
		if (reached <= 1) {
			Mark_Reachable(home, SPEED_FOOT, reachable, reached);
		}
		Cell best = CELL_NONE;
		int best_score = INT_MAX;
		for (int dy = -7; dy <= 7; dy++) {
			for (int dx = -7; dx <= 7; dx++) {
				int const away = std::max(abs(dx), abs(dy));
				if (away < 2) continue;
				Cell const at(home.X + dx, home.Y + dy);
				if (!Map.In_Local_Radar(at)) continue;
				if (reached > 1 && !reachable[dy + 10][dx + 10]) continue;

				CellClass & center = Map[at];
				if (center.Ramp != 0 || center.IsUnderBridge || center.WasUnderBridge
					|| (center.Overlay != OVERLAY_NONE && OverlayTypes[center.Overlay]->IsCrate)
					|| center.Cell_Solid_Occupier() != NULL || !center.Is_Clear_To_Move(SPEED_TRACK, true, true)
					|| !center.Can_Burrow_Here()) {
					continue;
				}
				int const height = center.Height;
				bool open = true;
				bool sloped_ring = false;
				for (int ny = -1; ny <= 1 && open; ny++) {
					for (int nx = -1; nx <= 1 && open; nx++) {
						if (nx == 0 && ny == 0) continue;
						Cell const cell(at.X + nx, at.Y + ny);
						if (!Map.In_Local_Radar(cell)) {
							open = false;
							break;
						}
						CellClass & here = Map[cell];
						open = abs(here.Height - height) <= 1 && !here.IsUnderBridge && !here.WasUnderBridge
							&& (here.Overlay == OVERLAY_NONE || !OverlayTypes[here.Overlay]->IsCrate)
							&& here.Cell_Solid_Occupier() == NULL && here.Is_Clear_To_Move(SPEED_TRACK, true, true);
						if (here.Height != height || here.Ramp != 0) sloped_ring = true;
					}
				}
				if (!open) continue;

				int order[4] = {};
				StartTimetable::Approach_Order(dx, dy, order);
				int const ex = dx + StartTimetable::APPROACH_SIDES[order[0]][0];
				int const ey = dy + StartTimetable::APPROACH_SIDES[order[0]][1];
				if (reached > 1 && !reachable[ey + 10][ex + 10]) continue;

				bool blocked = false;
				int adjacent_seats = 0;
				for (SeatType const & seat : Seats) {
					int const apart = std::max(abs(seat.Home.X - at.X), abs(seat.Home.Y - at.Y));
					if (apart == 0) {
						blocked = true;
						break;
					}
					if (apart == 1) adjacent_seats++;
				}
				for (ShipType const & ship : Ships) {
					if (ship.Landing != CELL_NONE && std::max(abs(ship.Landing.X - at.X), abs(ship.Landing.Y - at.Y)) < 5) {
						blocked = true;
						break;
					}
				}
				for (CarrierType const & carrier : Carriers) {
					Cell const & other = carrier.Ship.Landing;
					if (other != CELL_NONE && std::max(abs(other.X - at.X), abs(other.Y - at.Y)) < 5) {
						blocked = true;
						break;
					}
				}
				if (blocked) continue;

				int const score = StartTimetable::Landing_Score(dx, dy, sloped_ring, adjacent_seats);
				if (score < best_score) {
					best_score = score;
					best = at;
				}
			}
		}
		return(best);
	}

	Cell Home_Of(int house)
	{
		for (SeatType const & seat : Seats) {
			if (seat.House == house && seat.Seat == 0) return(seat.Home);
		}
		return(CELL_NONE);
	}

	Dir256 Facing_For_Approach(int side)
	{
		static Dir256 const _facing[4] = {DIR_S, DIR_E, DIR_W, DIR_N};
		return(_facing[side >= 0 && side < 4 ? side : 0]);
	}

	// A flying transport approaches from the side facing home when on the map so its rear hatch opens toward home.
	Cell Flight_Start(Cell const & landing, Cell const & home)
	{
		int order[4] = {};
		int const dx = home != CELL_NONE ? (int)landing.X - (int)home.X : 0;
		int const dy = home != CELL_NONE ? (int)landing.Y - (int)home.Y : 0;
		StartTimetable::Approach_Order(dx, dy, order);
		for (int pass = 0; pass < 2; pass++) {
			for (int cells = Config.FlightCells; cells > 2; cells--) {
				for (int i = 0; i < 4; i++) {
					int const side = order[i];
					int const sx = StartTimetable::APPROACH_SIDES[side][0];
					int const sy = StartTimetable::APPROACH_SIDES[side][1];
					if (pass == 0 && -(dx * sx + dy * sy) <= 0) continue;
					Cell const from(landing.X + sx * cells, landing.Y + sy * cells);
					if (Map.In_Radar(from)) return(from);
				}
			}
		}
		return(landing);
	}

	void Send_Ship(ShipType & ship, Cell const & home)
	{
		ship.Sent = true;
		HouseClass * house = Houses[ship.House];
		TechnoTypeClass const * type = Transport_Type(house);
		if (type == NULL || ship.Landing == CELL_NONE) {
			return;
		}
		ScenarioInit++;
		FootClass * transport = (FootClass *)type->Create_One_Of(house);
		ScenarioInit--;
		if (transport == NULL) {
			return;
		}
		transport->IsALoaner = true;
		transport->IdleTimer = TICKS_PER_MINUTE;
		transport->IsTeamRecruitable = false;
		transport->IsAutocreateRecruitable = false;

		int order[4] = {};
		if (home != CELL_NONE) {
			StartTimetable::Approach_Order((int)ship.Landing.X - (int)home.X, (int)ship.Landing.Y - (int)home.Y, order);
		} else {
			StartTimetable::Approach_Order(0, 0, order);
		}
		Coord const ground = Map[ship.Landing].Cell_Coord();
		bool placed = false;
		if (type->RTTI == RTTI_AIRCRAFTTYPE) {
			Cell const from = Flight_Start(ship.Landing, home);
			Dir256 const face = (from != ship.Landing) ? Direction(from, ship.Landing).As_Dir256() : Facing_For_Approach(order[0]);
			ScenarioInit++;
			placed = transport->Unlimbo(Coord(from), face);
			ScenarioInit--;
			if (placed) {
				transport->Assign_Mission(MISSION_MOVE);
				transport->Assign_Destination(&Map[ship.Landing]);
				transport->Commence();
			}
		} else {
			ScenarioInit++;
			placed = transport->Unlimbo(ground - Coord(0, 0, 400), Facing_For_Approach(order[0]));
			ScenarioInit--;
			if (placed) {
				transport->PositionCoord += Coord(0, 0, -CELL_LEPTON - transport->Height);
				transport->Assign_Destination(&Map[ship.Landing]);
				transport->Set_Speed(1);
				transport->Locomotion->Move_To(ship.Landing.As_Coord());
				transport->Assign_Mission(MISSION_MOVE);
				transport->Commence();
				new AnimClass(Rule->Dig, ground);
			}
		}
		if (!placed) {
			delete transport;
			return;
		}
		ship.Id = transport->Fetch_ID();
		DebugString("StartDelivery: frame %d %s's %s #%d is on its way to %d,%d\n", Now(), (char const *)house->IniName,
			(char const *)type->IniName, ship.Id, (int)ship.Landing.X, (int)ship.Landing.Y);
	}

	// Out of the hatch, onto a free cell beside the transport.
	bool Through_Hatch(FootClass * foot, ShipType const & ship, int seat)
	{
		FootClass const * transport = ship.Id != 0 ? Find_Foot(ship.Id) : NULL;
		if (transport == NULL) {
			return(false);
		}
		int const hatch = (int)transport->PrimaryFacing.Current().As_Dir8() + 4;
		for (int attempt = 0; attempt < 8; attempt++) {
			FacingType const face = (FacingType)((hatch + StartTimetable::Exit_Turn(seat, attempt)) % 8);
			Cell const exit = Adjacent_Cell(ship.Landing, face);
			if (foot->Can_Enter_Cell(&Map[exit]) != MOVE_OK) continue;
			if (foot->Unlimbo(Map[exit].Cell_Coord(), Facing_Dir(face))) return(true);
		}
		return(false);
	}

	/*
	 * Puts one seat on the map: out of the hatch if a cell beside the transport will take it, else straight where it was
	 * going, else as near to that as there is room. Whichever it is, on this frame.
	 */
	void Let_Out(SeatType & seat)
	{
		FootClass * foot = Find_Foot(seat.Id);
		if (foot == NULL || !foot->IsInLimbo) {
			seat.Out = true;
			return;
		}
		char const * how = "hatch";
		bool placed = false;
		for (ShipType const & ship : Ships) {
			if (!placed && ship.House == seat.House) placed = Through_Hatch(foot, ship, seat.Seat);
		}
		if (!placed) {
			how = "in place";
			placed = foot->Unlimbo(Map[seat.Home].Cell_Coord(), DIR_N);
		}
		if (!placed) {
			how = "nearby";
			placed = Scan_Place_Object(foot, seat.Home) != 0;
		}
		Cell const at = foot->PositionCoord.As_Cell();
		DebugString("StartDelivery: frame %d seat %d %s %s #%d at %d,%d (%s)%s\n", Now(), seat.Seat, (char const *)foot->House->IniName,
			(char const *)foot->TClass->IniName, seat.Id, (int)at.X, (int)at.Y, how, placed ? "" : " NOT PLACED");
		if (!placed) {
			return;		// Tried again every frame until there is room.
		}
		seat.Out = true;
		if (at != seat.Home) {
			foot->Assign_Mission(MISSION_MOVE);
			foot->Assign_Destination(&Map[seat.Home]);
			foot->Commence();
		} else {
			foot->Assign_Mission(MISSION_GUARD);
			foot->Commence();
		}
	}

	// Nothing that is out does anything but drive to its place and stand there.
	// Returns whether everybody is there. One that stopped short sets off again as soon as its place is free.
	bool Hold_Still(void)
	{
		bool gathered = true;
		for (SeatType const & seat : Seats) {
			FootClass * foot = Find_Foot(seat.Id);
			if (foot == NULL) continue;
			if (!seat.Out || foot->IsInLimbo || foot->NavCom != NULL || foot->Locomotion->Is_Moving()) {
				gathered = false;
				continue;
			}
			if (foot->PositionCoord.As_Cell() != seat.Home && foot->Can_Enter_Cell(&Map[seat.Home]) == MOVE_OK) {
				gathered = false;
				foot->Assign_Mission(MISSION_MOVE);
				foot->Assign_Destination(&Map[seat.Home]);
				continue;
			}
			if (foot->Get_Mission() != MISSION_GUARD && foot->MissionQueue != MISSION_GUARD) {
				foot->Assign_Mission(MISSION_GUARD);
			}
		}
		return(gathered);
	}

	// Out of time: whoever is not standing on its place is set on it. All are lifted first, so that none is in the way of
	// another whatever crowd they are stuck in.
	void Put_In_Place(void)
	{
		std::vector<std::pair<FootClass *, Cell>> late;
		for (SeatType & seat : Seats) {
			FootClass * foot = Find_Foot(seat.Id);
			if (foot == NULL) continue;
			if (!foot->IsInLimbo) {
				if (foot->PositionCoord.As_Cell() == seat.Home && foot->NavCom == NULL && !foot->Locomotion->Is_Moving()) continue;
				foot->Assign_Destination(NULL);
				foot->Limbo();
			}
			seat.Out = true;
			late.push_back({foot, seat.Home});
		}
		for (auto const & one : late) {
			FootClass * foot = one.first;
			bool placed = foot->Unlimbo(Map[one.second].Cell_Coord(), DIR_N);
			bool const home = placed;
			if (!placed) {
				placed = Scan_Place_Object(foot, one.second) != 0;
			}
			DebugString("StartDelivery: frame %d %s's %s #%d was late and is set %s %d,%d%s\n", Now(), (char const *)foot->House->IniName,
				(char const *)foot->TClass->IniName, (int)foot->Fetch_ID(), home ? "on" : "beside", (int)one.second.X, (int)one.second.Y, placed ? "" : " NOT PLACED");
			if (placed) {
				foot->Assign_Mission(MISSION_GUARD);
			}
		}
	}

	// Only for a transport no list holds any more (Is_Held).
	void Let_Go(ShipType const & ship)
	{
		FootClass * transport = ship.Id != 0 ? Find_Foot(ship.Id) : NULL;
		if (transport == NULL) {
			return;
		}
		transport->Assign_Destination(NULL);
		transport->Assign_Mission(MISSION_RETREAT);
		if (transport->Ready_To_Commence()) transport->Commence();
	}

	// Every transport is let go on the same frame. With the list empty nothing holds them any more.
	void Send_Off(void)
	{
		std::vector<ShipType> const leaving = std::move(Ships);
		Ships.clear();
		for (ShipType const & ship : leaving) {
			Let_Go(ship);
		}
	}

	// The respawn transports: each is sent in time to be down when its survivor is due, and leaves soon after that frame
	// whatever became of the survivor.
	void Carriers_AI(void)
	{
		for (CarrierType & carrier : Carriers) {
			if (carrier.Ship.Sent) continue;
			if (carrier.Ship.House < 0 || carrier.Ship.House >= Houses.Count() || Houses[carrier.Ship.House] == NULL) {
				carrier.Ship.Sent = true;
				continue;
			}
			HouseClass * house = Houses[carrier.Ship.House];
			TechnoTypeClass const * type = Transport_Type(house);
			bool const flies = type != NULL && type->RTTI == RTTI_AIRCRAFTTYPE;
			StartTimetable::Timing const & timing = Plan.TouchDown > 0 ? Plan : Config.Timing;
			int const down = carrier.Due - timing.HatchOpen;
			if ((int)Frame < down - (flies ? timing.TouchDown : Config.SurfaceFrames)) continue;
			if (house->IsDefeated) {
				carrier.Ship.Sent = true;
			} else {
				Send_Ship(carrier.Ship, carrier.Home);
			}
		}
		std::vector<ShipType> leaving;
		for (CarrierType const & carrier : Carriers) {
			if ((int)Frame >= carrier.Due + Config.Timing.Settle) leaving.push_back(carrier.Ship);
		}
		std::erase_if(Carriers, [](CarrierType const & carrier) { return((int)Frame >= carrier.Due + Config.Timing.Settle); });
		for (ShipType const & ship : leaving) {
			Let_Go(ship);
		}
	}

	void Tell(char const * text)
	{
		Session.Messages.Add_Message(NULL, 0, text, PlayerPtr != NULL ? PlayerPtr->Scheme : 0,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	void Open_Orders(void)
	{
		for (SeatType const & seat : Seats) {
			FootClass * foot = Find_Foot(seat.Id);
			// A computer's unit takes up what it was made for.
			if (foot == NULL || foot->IsInLimbo || foot->House == NULL || foot->House->Is_Human_Player()) continue;
			if (seat.Goal != CELL_NONE) {
				foot->Assign_Destination(&Map[seat.Goal]);
				foot->Assign_Mission(MISSION_MOVE);
			} else {
				foot->Assign_Mission((MissionType)seat.Mission);
			}
		}
		Active = false;
		DebugString("StartDelivery: frame %d orders open for everybody\n", Now());
		Tell("Battlefield control established.");
		Seats.clear();
	}
}


void StartDelivery::Default_Settings(void)
{
	Config = ConfigType();
}


void StartDelivery::Read_INI(CCINIClass const & ini)
{
	Config.Enabled = ini.Get_Bool(SECTION, "Enabled", Config.Enabled);
	char name[32];
	ini.Get_String(SECTION, "GDITransport", Config.Transport[0], name, sizeof(name));
	std::snprintf(Config.Transport[0], sizeof(Config.Transport[0]), "%s", name);
	ini.Get_String(SECTION, "NodTransport", Config.Transport[1], name, sizeof(name));
	std::snprintf(Config.Transport[1], sizeof(Config.Transport[1]), "%s", name);
	Config.Timing.TouchDown = std::clamp(ini.Get_Int(SECTION, "TouchDown", Config.Timing.TouchDown), 1, 900);
	Config.Timing.HatchOpen = std::clamp(ini.Get_Int(SECTION, "HatchOpen", Config.Timing.HatchOpen), 0, 300);
	Config.Timing.SeatGap = std::clamp(ini.Get_Int(SECTION, "SeatGap", Config.Timing.SeatGap), 1, 100);
	Config.Timing.Settle = std::clamp(ini.Get_Int(SECTION, "Settle", Config.Timing.Settle), 0, 300);
	Config.Timing.GatherLimit = std::clamp(ini.Get_Int(SECTION, "GatherLimit", Config.Timing.GatherLimit), 0, 3000);
	Config.SurfaceFrames = std::clamp(ini.Get_Int(SECTION, "SurfaceFrames", Config.SurfaceFrames), 0, 900);
	Config.FlightCells = std::clamp(ini.Get_Int(SECTION, "FlightCells", Config.FlightCells), 3, 60);
}


void StartDelivery::Reset(void)
{
	Active = false;
	StartFrame = 0;
	ReleaseAt = 0;
	MostSeats = 0;
	NextSeat = 0;
	Seats.clear();
	Ships.clear();
	Carriers.clear();
}


bool StartDelivery::Is_Wanted(void)
{
	// The map editor needs the armies in place and combat enabled on the very first tick.
	if (LivePlay::Pending() || LivePlay::Active()) return false;
	if (!Config.Enabled || Session.Type == GAME_NORMAL || !Rulesets::Is_Definitive() || Scen->Special.IsCaptureTheFlag) {
		return(false);
	}
	// These modes bring their players in by their own rules. Land Rush (a cluster start) has everybody
	// in one spot in the middle, where the transports would crowd each other.
	GameModeType const & mode = GameModes::Active();
	return(!mode.DiscArena && !mode.DropshipMode && !mode.Horde && mode.Start != MODESTART_CLUSTER);
}


void StartDelivery::Begin(int units_before, int infantry_before)
{
	Reset();
	if (!Is_Wanted()) {
		return;
	}
	StartFrame = Frame;
	Plan = Config.Timing;

	struct Entry
	{
		StartTimetable::Passenger Key;
		FootClass * Foot;
	};
	std::vector<std::vector<Entry>> armies(Houses.Count());
	int made = 0;
	auto take = [&](FootClass * foot, int kind) {
		if (foot == NULL || foot->IsInLimbo || !foot->IsActive || foot->House == NULL || foot->House->IsObserver || foot->House->Class->IsMultiplayPassive) return;
		armies[foot->House->HeapID].push_back({{kind, foot->TClass->Raw_Cost(), foot->TClass->Fetch_Heap_ID(), made++}, foot});
	};
	for (int index = units_before; index < Units.Count(); index++) {
		UnitClass * unit = Units[index];
		take(unit, unit != NULL && Rule->Is_Base_Unit(unit->Class) ? StartTimetable::CLASS_BASE : StartTimetable::CLASS_VEHICLE);
	}
	for (int index = infantry_before; index < Infantry.Count(); index++) {
		take(Infantry[index], StartTimetable::CLASS_INFANTRY);
	}

	for (std::vector<Entry> & army : armies) {
		std::sort(army.begin(), army.end(), [](Entry const & a, Entry const & b) { return(StartTimetable::Leaves_Before(a.Key, b.Key)); });
		for (int index = 0; index < (int)army.size(); index++) {
			FootClass * foot = army[index].Foot;
			SeatType seat;
			seat.House = foot->House->HeapID;
			seat.Seat = index;
			seat.Id = foot->Fetch_ID();
			seat.Home = foot->PositionCoord.As_Cell();
			seat.Mission = foot->MissionQueue != MISSION_NONE ? foot->MissionQueue : foot->Get_Mission();
			if (foot->NavCom != NULL) {
				seat.Goal = foot->NavCom->Center_Coord().As_Cell();
			}
			Seats.push_back(seat);
		}
		MostSeats = std::max(MostSeats, (int)army.size());
	}
	if (Seats.empty()) {
		return;
	}
	for (std::vector<Entry> & army : armies) {
		for (Entry & entry : army) {
			entry.Foot->Assign_Destination(NULL);
			entry.Foot->Limbo();
		}
	}
	for (SeatType const & seat : Seats) {
		if (seat.Seat != 0) continue;
		ShipType ship;
		ship.House = seat.House;
		ship.Landing = Find_Landing(seat.Home);
		Ships.push_back(ship);
		if (ship.Landing == CELL_NONE) {
			DebugString("StartDelivery: no room for %s's transport near %d,%d; its units appear in place\n",
				(char const *)Houses[seat.House]->IniName, (int)seat.Home.X, (int)seat.Home.Y);
		}
	}
	ReleaseAt = StartTimetable::Release_Frame(Plan, MostSeats);
	Active = true;
	DebugString("StartDelivery: %d units for %d houses, %d seats, transports leave on frame %d\n", (int)Seats.size(), (int)Ships.size(), MostSeats, ReleaseAt);
}


void StartDelivery::AI(void)
{
	Carriers_AI();
	if (!Active) {
		return;
	}
	int const now = Now();
	if (now == 0) {
		Speak(VOX_CONTROL_ESTABLISHED);		// "Establishing battlefield control. Stand by."
		Tell("Establishing battlefield control. Stand by.");
	}

	for (ShipType & ship : Ships) {
		if (ship.Sent) continue;
		TechnoTypeClass const * type = Transport_Type(Houses[ship.House]);
		bool const flies = type != NULL && type->RTTI == RTTI_AIRCRAFTTYPE;
		if (flies || now >= Plan.TouchDown - Config.SurfaceFrames) {
			Send_Ship(ship, Home_Of(ship.House));
		}
	}
	if (now == Plan.TouchDown) {
		for (ShipType const & ship : Ships) {
			FootClass const * transport = ship.Id != 0 ? Find_Foot(ship.Id) : NULL;
			if (transport == NULL) continue;
			DebugString("StartDelivery: frame %d touch down, %s's transport #%d is at height %d%s\n", now, (char const *)Houses[ship.House]->IniName,
				ship.Id, transport->HeightAGL, (transport->HeightAGL != 0 || transport->Locomotion->Is_Moving_Now()) ? ", NOT DOWN YET" : "");
		}
	}
	while (NextSeat < MostSeats && now >= StartTimetable::Seat_Frame(Plan, NextSeat)) {
		NextSeat++;
	}
	for (SeatType & seat : Seats) {
		if (seat.Seat < NextSeat && !seat.Out) {
			Let_Out(seat);
		}
	}
	bool const gathered = Hold_Still();
	if (now >= ReleaseAt && !Ships.empty()) {
		Send_Off();
	}
	if (StartTimetable::Opens(Plan, now, ReleaseAt, gathered)) {
		if (!gathered) {
			Put_In_Place();
		}
		Open_Orders();
	}
}


bool StartDelivery::Is_Active(void)
{
	return(Active && Session.Type != GAME_NORMAL);
}


bool StartDelivery::Is_Tunnel_Transport(TechnoTypeClass const * type)
{
	return(Config.Enabled && type != NULL && type->RTTI == RTTI_UNITTYPE
		&& (type->IniName == Config.Transport[0] || type->IniName == Config.Transport[1]));
}


bool StartDelivery::Is_Held(FootClass const * foot)
{
	if (foot == NULL || !foot->IsALoaner) {
		return(false);
	}
	for (CarrierType const & carrier : Carriers) {
		if (carrier.Ship.Id != 0 && carrier.Ship.Id == foot->Fetch_ID()) return(true);
	}
	if (!Active) {
		return(false);
	}
	for (ShipType const & ship : Ships) {
		if (ship.Id != 0 && ship.Id == foot->Fetch_ID()) return(true);
	}
	return(false);
}


bool StartDelivery::Is_Shielded(HouseClass const * house)
{
	return(Active && Session.Type != GAME_NORMAL && house != NULL && !house->Class->IsMultiplayPassive);
}


bool StartDelivery::Refuses_Event(int type)
{
	if (!Active || Session.Type == GAME_NORMAL) {
		return(false);
	}
	switch (type) {
		case EventClass::POWERON:
		case EventClass::POWEROFF:
		case EventClass::MEGAMISSION:
		case EventClass::MEGAMISSION_F:
		case EventClass::IDLE:
		case EventClass::SCATTER:
		case EventClass::DEPLOY:
		case EventClass::PLACE:
		case EventClass::PRODUCE:
		case EventClass::SUSPEND:
		case EventClass::ABANDON:
		case EventClass::PRIMARY:
		case EventClass::SPECIAL_PLACE:
		case EventClass::REPAIR:
		case EventClass::SELL:
		case EventClass::SELLCELL:
		case EventClass::ARCHIVE:
		case EventClass::REVERSE_MOVE:
		case EventClass::PRONE_HOLD:
		case EventClass::BUILD_QUEUE:
		case EventClass::WALL_PLAN:
		case EventClass::PAVE_PLAN:
		case EventClass::STANCE_SET:
		case EventClass::LIGHT_MODE:
		case EventClass::UPGRADE_SELL:
		case EventClass::EJECT_PASSENGER:
			return(true);

		default:
			return(false);
	}
}


bool StartDelivery::Brings_Back(void)
{
	return(Is_Wanted() && GameModes::Active().SoleSurvivor && GameModes::Active().RespawnSeconds > 0);
}


int StartDelivery::Carry_Frames(void)
{
	StartTimetable::Timing const & timing = Plan.TouchDown > 0 ? Plan : Config.Timing;
	return(timing.TouchDown + timing.HatchOpen);
}


void StartDelivery::Carry_Back(HouseClass const * house, Cell const & home, int due)
{
	CarrierType carrier;
	carrier.Ship.House = house->HeapID;
	carrier.Ship.Landing = Find_Landing(home);
	carrier.Home = home;
	carrier.Due = due;
	Carriers.push_back(carrier);
	DebugString("StartDelivery: frame %d a transport is called for %s, landing %d,%d near %d,%d, out on frame %d\n", (int)Frame, (char const *)house->IniName,
		(int)carrier.Ship.Landing.X, (int)carrier.Ship.Landing.Y, (int)home.X, (int)home.Y, due);
}


bool StartDelivery::Is_Carrying(HouseClass const * house)
{
	return(std::any_of(Carriers.begin(), Carriers.end(), [&](CarrierType const & carrier) { return(carrier.Ship.House == house->HeapID && !carrier.Out); }));
}


bool StartDelivery::Let_Out_Carried(FootClass * foot)
{
	for (CarrierType & carrier : Carriers) {
		if (carrier.Ship.House != foot->House->HeapID || carrier.Out) continue;
		bool const hatch = Through_Hatch(foot, carrier.Ship, 0);
		carrier.Out = hatch || Scan_Place_Object(foot, carrier.Home, 1, 32) != 0;
		if (carrier.Out) {
			FootClass const * transport = carrier.Ship.Id != 0 ? Find_Foot(carrier.Ship.Id) : NULL;
			Cell const at = foot->PositionCoord.As_Cell();
			DebugString("StartDelivery: frame %d %s's %s is back at %d,%d (%s), transport at height %d\n", (int)Frame, (char const *)foot->House->IniName,
				(char const *)foot->TClass->IniName, (int)at.X, (int)at.Y, hatch ? "hatch" : "nearby", transport != NULL ? transport->HeightAGL : -1);
		}
		return(carrier.Out);
	}
	return(false);
}


std::vector<Cell> StartDelivery::Carried_Enemies(HouseClass const * house)
{
	std::vector<Cell> cells;
	for (CarrierType const & carrier : Carriers) {
		HouseClass const * other = Houses[carrier.Ship.House];
		if (!carrier.Out && other != house && !(house->Is_Ally(other) && other->Is_Ally(house))) cells.push_back(carrier.Home);
	}
	return(cells);
}


bool StartDelivery::Is_Carrier(TechnoClass const * techno)
{
	if (techno == NULL || !Config.Enabled || Session.Type == GAME_NORMAL || !techno->Is_Foot() || !techno->IsALoaner || !GameModes::Active().SoleSurvivor) {
		return(false);
	}
	return(((FootClass const *)techno)->Team == NULL
		&& (techno->TClass->IniName == Config.Transport[0] || techno->TClass->IniName == Config.Transport[1]));
}


int StartDelivery::Carriers_Of(HouseClass const * house)
{
	if (!Config.Enabled || Session.Type == GAME_NORMAL || !GameModes::Active().SoleSurvivor) {
		return(0);
	}
	int count = 0;
	for (int index = 0; index < Units.Count(); index++) {
		if (Units[index] != NULL && Units[index]->House == house && Is_Carrier(Units[index])) count++;
	}
	for (int index = 0; index < Aircraft.Count(); index++) {
		if (Aircraft[index] != NULL && Aircraft[index]->House == house && Is_Carrier(Aircraft[index])) count++;
	}
	return(count);
}


bool StartDelivery::Has_State(void)
{
	return(Active || !Carriers.empty());
}


void StartDelivery::Active_Landing_Zones(std::vector<Cell> & out)
{
	out.clear();
	if (Active) {
		for (ShipType const & ship : Ships) {
			if (ship.Sent && ship.Landing != CELL_NONE) {
				out.push_back(ship.Landing);
			}
		}
	}
	for (CarrierType const & carrier : Carriers) {
		if (!carrier.Out && carrier.Ship.Sent && carrier.Ship.Landing != CELL_NONE) {
			out.push_back(carrier.Ship.Landing);
		}
	}
}


unsigned StartDelivery::CRC(void)
{
	unsigned value = (unsigned)(Active ? 1 : 0);
	value = value * 33u + (unsigned)StartFrame;
	value = value * 33u + (unsigned)ReleaseAt;
	value = value * 33u + (unsigned)MostSeats;
	value = value * 33u + (unsigned)NextSeat;
	value = value * 33u + (unsigned)Plan.TouchDown;
	value = value * 33u + (unsigned)Plan.HatchOpen;
	value = value * 33u + (unsigned)Plan.SeatGap;
	value = value * 33u + (unsigned)Plan.Settle;
	value = value * 33u + (unsigned)Plan.GatherLimit;
	for (SeatType const & seat : Seats) {
		value = value * 33u + (unsigned)(seat.Id * 2 + (seat.Out ? 1 : 0));
	}
	for (ShipType const & ship : Ships) {
		value = value * 33u + (unsigned)ship.Id;
	}
	for (CarrierType const & carrier : Carriers) {
		value = value * 33u + (unsigned)(carrier.Ship.Id * 2 + (carrier.Out ? 1 : 0));
		value = value * 33u + (unsigned)(carrier.Due + carrier.Ship.Landing.X * 512 + carrier.Ship.Landing.Y);
	}
	return(value);
}


void StartDelivery::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Start_Delivery) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	stream.Serialize(Active);
	stream.Serialize(StartFrame);
	stream.Serialize(ReleaseAt);
	stream.Serialize(MostSeats);
	stream.Serialize(NextSeat);
	stream.Serialize(Plan.TouchDown);
	stream.Serialize(Plan.HatchOpen);
	stream.Serialize(Plan.SeatGap);
	stream.Serialize(Plan.Settle);
	stream.Serialize(Plan.GatherLimit);

	int seats = (int)Seats.size();
	int ships = (int)Ships.size();
	stream.Serialize(seats);
	stream.Serialize(ships);
	if (stream.Is_Loading()) {
		if (seats < 0 || seats > 4096 || ships < 0 || ships > 256) {
			stream.Fail();
			Reset();
			return;
		}
		Seats.assign((size_t)seats, SeatType{});
		Ships.assign((size_t)ships, ShipType{});
	}
	for (SeatType & seat : Seats) {
		stream.Serialize(seat.House);
		stream.Serialize(seat.Seat);
		stream.Serialize(seat.Id);
		stream.Serialize(seat.Home.X);
		stream.Serialize(seat.Home.Y);
		stream.Serialize(seat.Mission);
		stream.Serialize(seat.Goal.X);
		stream.Serialize(seat.Goal.Y);
		stream.Serialize(seat.Out);
	}
	for (ShipType & ship : Ships) {
		stream.Serialize(ship.House);
		stream.Serialize(ship.Landing.X);
		stream.Serialize(ship.Landing.Y);
		stream.Serialize(ship.Id);
		stream.Serialize(ship.Sent);
	}

	if (stream.Version() >= SaveStamps::Survivor_Carriers) {
		int carriers = (int)Carriers.size();
		stream.Serialize(carriers);
		if (stream.Is_Loading()) {
			if (carriers < 0 || carriers > 256) {
				stream.Fail();
				Reset();
				return;
			}
			Carriers.assign((size_t)carriers, CarrierType{});
		}
		for (CarrierType & carrier : Carriers) {
			stream.Serialize(carrier.Ship.House);
			stream.Serialize(carrier.Ship.Landing.X);
			stream.Serialize(carrier.Ship.Landing.Y);
			stream.Serialize(carrier.Ship.Id);
			stream.Serialize(carrier.Ship.Sent);
			stream.Serialize(carrier.Home.X);
			stream.Serialize(carrier.Home.Y);
			stream.Serialize(carrier.Due);
			stream.Serialize(carrier.Out);
		}
	} else if (stream.Is_Loading()) {
		Carriers.clear();
	}
}
