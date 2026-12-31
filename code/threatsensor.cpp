/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "threatsensor.h"

#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_uicontrol.h"
#include "actionline.h"
#include "actionspot.h"
#include "building.h"
#include "builtype.h"
#include "coord.h"
#include "dsurface.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "ion.h"
#include "msglist.h"
#include "rules.h"
#include "session.h"
#include "spawner.h"
#include "surface.h"
#include "techno.h"
#include "uicontrol.h"
#include "win.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>


namespace {

/*
 * The sensors and the attackers they cover are gathered every THREAT_SCAN_FRAMES game frames;
 * each draw re-checks the gathered attackers against the live game, so a line drops the
 * moment its attacker dies, retargets or a sensor goes offline. Attacks are shown first, at
 * most THREAT_MAX_ATTACK_LINES, nearest to their target first and at most THREAT_MAX_PER_TARGET
 * on any one structure; approaches fill the slots left up to THREAT_MAX_LINES, nearest to their
 * destination first and at most THREAT_MAX_PER_DESTINATION to any one cell.
 */
int const THREAT_SCAN_FRAMES = 4;
int const THREAT_MAX_SENSORS = 16;
int const THREAT_MAX_CANDIDATES = 32;
int const THREAT_MAX_ATTACK_LINES = 12;
int const THREAT_MAX_LINES = 16;
int const THREAT_MAX_PER_TARGET = 4;
int const THREAT_MAX_PER_DESTINATION = 3;
int const THREAT_MAX_STRUCTURES = 512;

// Lines to one structure end this far apart (leptons) so they do not draw over each other.
int const THREAT_FAN_LEPTONS = 40;

// Dotted: dashes two pixels long, marching one step every THREAT_DASH_MS toward the target.
int const THREAT_DASH_LENGTH = 2;
int const THREAT_DASH_MS = 40;
int const THREAT_LINE_ALPHA = 208;

// Blink period of the box on a structure attacked by something hidden, and of the radar marks.
unsigned const THREAT_BLINK_MS = 400;
int const THREAT_BOX_LEPTONS = 200;

// An approach: a thin line of longer, fainter dashes marching slower, and a small diamond at the destination.
int const APPROACH_DASH_LENGTH = 4;
int const APPROACH_DASH_MS = 80;
int const APPROACH_LINE_ALPHA = 160;
int const APPROACH_MARK_LEPTONS = 96;

enum SensorCoverType {
	COVER_NONE,
	COVER_VISIBLE,
	COVER_CLOAKED
};

struct SensorEntry
{
	BuildingClass const * Building;
	int Index;
};

struct CandidateEntry
{
	TechnoClass const * Attacker;
	int Index;
	int Range;
	AbstractClass const * Destination;
};

// Target is the structure attacked, or NULL for an approach to Destination.
struct ThreatEntry
{
	TechnoClass const * Attacker;
	BuildingClass const * Target;
	Coord Destination;
	bool Hidden;
	int Rank;
};

int _ScanFrame = -1;
std::vector<SensorEntry> _Sensors;
std::vector<CandidateEntry> _Candidates;
std::vector<CandidateEntry> _Approaches;
std::vector<Coord> _Structures;
std::vector<Point2D> _RadarPixels;


bool Viewer_Ready(void)
{
	return(PlayerPtr != NULL && !Debug_Map && !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated && !Spawner_Frame_Checksum());
}


// The local player, or in a multiplayer or skirmish match a playing house allied both ways.
bool Is_Friendly_Player_House(HouseClass const * house)
{
	if (house == NULL || PlayerPtr == NULL) {
		return(false);
	}
	if (house == PlayerPtr) {
		return(true);
	}
	if (Session.Type == GAME_NORMAL || house->IsDefeated || house->Class == NULL || house->Class->IsMultiplayPassive) {
		return(false);
	}
	return(PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr));
}


/*
 * The type giving building its threat sensor: its own (the Civilian Array), or the owner's working
 * Threat Rating Node plugged into it. NULL when it has none.
 */
BuildingTypeClass const * Sensor_Type(BuildingClass const * building)
{
	if (building->Class->IsThreatSensor) {
		return(building->Class);
	}
	if (building->UpgradeLevel == 0 || !building->House->Is_Threat_Node_Host(building)) {
		return(NULL);
	}
	for (int index = 0; index < BUILDING_UPGRADE_MAX; index++) {
		BuildingTypeClass const * plug = building->Upgrades[index];
		if (plug != NULL && plug->IsThreatNode && plug->IsThreatSensor) {
			return(plug);
		}
	}
	return(NULL);
}


bool Sensor_Online(BuildingClass const * building)
{
	BuildingTypeClass const * const sensor = Sensor_Type(building);
	if (sensor == NULL || building->IsInLimbo || building->Strength <= 0) {
		return(false);
	}
	if (building->Mission == MISSION_CONSTRUCTION || building->Mission == MISSION_DECONSTRUCTION) {
		return(false);
	}
	if (building->StunDuration > 0) {
		return(false);
	}
	// An ion storm takes the threat sensors down with the radar until it passes.
	if (IonStormClass::Is_Ion_Storm_Active()) {
		return(false);
	}
	// The Civilian Array draws no power itself, so low power is read from its owner.
	if (sensor->IsThreatSensorNeedsPower && (!building->Is_Powered_On() || building->House->Power_Fraction() < 1.0)) {
		return(false);
	}
	return(true);
}


bool Is_Hostile_House(HouseClass const * house)
{
	if (house == NULL || house == PlayerPtr || house->Class == NULL || house->Class->IsMultiplayPassive) {
		return(false);
	}
	return(!(PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr)));
}


bool Is_Enemy_Attacker(TechnoClass const * techno)
{
	// Structures count too: a deployed artillery piece or Tick Tank is one.
	if (techno->TarCom == NULL || techno->IsInLimbo || techno->Strength <= 0) {
		return(false);
	}
	return(Is_Hostile_House(techno->House) && !techno->Is_Radar_Jammed());
}


/*
 * Where an enemy unit, soldier or aircraft has been sent, or NULL. A passenger or a carried
 * vehicle is in limbo, so a loaded transport or a carrier stands for its load.
 */
AbstractClass const * Ordered_Destination(TechnoClass const * techno)
{
	if (techno->RTTI != RTTI_UNIT && techno->RTTI != RTTI_INFANTRY && techno->RTTI != RTTI_AIRCRAFT) {
		return(NULL);
	}
	if (techno->IsInLimbo || techno->Strength <= 0 || !Is_Hostile_House(techno->House) || techno->Is_Radar_Jammed()) {
		return(NULL);
	}
	FootClass const * foot = static_cast<FootClass const *>(techno);
	// A tunnelling unit's NavCom is only the next leg of its planned route; the order is the route's far end.
	int const legs = foot->RouteQueue.Count();
	if (legs > 0 && foot->RouteQueue[legs - 1] != NULL) {
		return(foot->RouteQueue[legs - 1]);
	}
	return(foot->NavCom);
}


bool Near_Player_Structure(Coord const & where, int range)
{
	long long const reach = (long long)range * CELL_LEPTON_W;
	for (Coord const & structure : _Structures) {
		long long const dx = structure.X - where.X;
		long long const dy = structure.Y - where.Y;
		if (dx * dx + dy * dy <= reach * reach) {
			return(true);
		}
	}
	return(false);
}


bool Concealed_From_Player(TechnoClass const * techno)
{
	if (techno->Visual_Character() == VISUAL_HIDDEN) {
		return(true);
	}
	// The game itself shows a buried unit under a cell the player's sensor arrays cover (its box and health bar).
	return(!techno->Not_Underground() && !techno->Is_Sensed_By_Player());
}


BuildingClass const * Threatened_Structure(TechnoClass const * attacker)
{
	AbstractClass const * target = attacker->TarCom;
	if (target == NULL || target->RTTI != RTTI_BUILDING) {
		return(NULL);
	}
	BuildingClass const * building = (BuildingClass const *)target;
	if (building->IsInLimbo || building->Strength <= 0 || !Is_Friendly_Player_House(building->House)) {
		return(NULL);
	}
	return(building);
}


// approach_range, when given, receives the largest approach range of the sensors covering where.
SensorCoverType Sensor_Cover(Coord const & where, int * approach_range = NULL)
{
	SensorCoverType cover = COVER_NONE;
	if (approach_range != NULL) {
		*approach_range = 0;
	}
	for (SensorEntry const & entry : _Sensors) {
		if (entry.Index >= Buildings.Count() || Buildings[entry.Index] != entry.Building) {
			continue;
		}
		BuildingClass const * building = entry.Building;
		if (!Is_Friendly_Player_House(building->House) || !Sensor_Online(building)) {
			continue;
		}
		BuildingTypeClass const * const sensor = Sensor_Type(building);
		int const radius = sensor->ThreatSensorRadius;
		if (radius > 0 && Distance(building->Center_Coord(), where) > radius * CELL_LEPTON_W) {
			continue;
		}
		if (approach_range != NULL) {
			*approach_range = std::max(*approach_range, sensor->ThreatSensorApproachRange);
		}
		if (sensor->IsThreatSensorSeesCloaked) {
			cover = COVER_CLOAKED;
		} else if (cover == COVER_NONE) {
			cover = COVER_VISIBLE;
		}
	}
	return(cover);
}


void Scan(void)
{
	_ScanFrame = Frame;
	_Sensors.clear();
	_Candidates.clear();
	_Approaches.clear();
	_Structures.clear();

	int approach_range = 0;
	for (int index = 0; index < Buildings.Count() && (int)_Sensors.size() < THREAT_MAX_SENSORS; index++) {
		BuildingClass const * building = Buildings[index];
		if (Is_Friendly_Player_House(building->House) && Sensor_Online(building)) {
			_Sensors.push_back(SensorEntry{building, index});
			approach_range = std::max(approach_range, Sensor_Type(building)->ThreatSensorApproachRange);
		}
	}
	if (_Sensors.empty()) {
		return;
	}

	if (approach_range > 0) {
		for (int index = 0; index < Buildings.Count() && (int)_Structures.size() < THREAT_MAX_STRUCTURES; index++) {
			BuildingClass const * building = Buildings[index];
			// A deployed vehicle or mine in the field is not the base: traffic near it is not an approach.
			if (!building->IsInLimbo && building->Strength > 0 && !building->Class->IsInvisibleInGame && !building->Class->Is_Mobile_Deployer()
				&& Is_Friendly_Player_House(building->House)) {
				_Structures.push_back(building->Center_Coord());
			}
		}
	}

	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (Is_Enemy_Attacker(techno)) {
			BuildingClass const * target = Threatened_Structure(techno);
			if (target != NULL) {
				Coord const where = techno->Center_Coord();
				if (Sensor_Cover(where) != COVER_NONE) {
					_Candidates.push_back(CandidateEntry{techno, index, Distance(where, target->Center_Coord()), NULL});
				}
				continue;
			}
		}
		if (_Structures.empty()) {
			continue;
		}
		AbstractClass const * destination = Ordered_Destination(techno);
		if (destination == NULL) {
			continue;
		}
		Coord const where = techno->Center_Coord();
		int range = 0;
		if (Sensor_Cover(where, &range) == COVER_NONE || range <= 0) {
			continue;
		}
		Coord const end = destination->Center_Coord();
		if (!Near_Player_Structure(end, range)) {
			continue;
		}
		_Approaches.push_back(CandidateEntry{techno, index, Distance(where, end), destination});
	}

	for (std::vector<CandidateEntry> * list : {&_Candidates, &_Approaches}) {
		std::sort(list->begin(), list->end(), [](CandidateEntry const & a, CandidateEntry const & b) {
			return(a.Range != b.Range ? a.Range < b.Range : a.Index < b.Index);
		});
		if ((int)list->size() > THREAT_MAX_CANDIDATES) {
			list->resize(THREAT_MAX_CANDIDATES);
		}
	}
}


// A removal from Buildings or Technos moves every later slot, which strands the gathered entries.
bool Gathered_Slots_Moved(void)
{
	for (SensorEntry const & entry : _Sensors) {
		if (entry.Index >= Buildings.Count() || Buildings[entry.Index] != entry.Building) {
			return(true);
		}
	}
	for (std::vector<CandidateEntry> const * list : {&_Candidates, &_Approaches}) {
		for (CandidateEntry const & candidate : *list) {
			if (candidate.Index >= Technos.Count() || Technos[candidate.Index] != candidate.Attacker) {
				return(true);
			}
		}
	}
	return(false);
}


/*
 * Fills threats with what to show now and returns how many. Gathered pointers are only
 * dereferenced after their slot in Buildings or Technos is seen to still hold them.
 */
int Collect_Threats(ThreatEntry (&threats)[THREAT_MAX_LINES])
{
	if (!Viewer_Ready()) {
		_Sensors.clear();
		_Candidates.clear();
		_Approaches.clear();
		_Structures.clear();
		_ScanFrame = -1;
		return(0);
	}
	if (_ScanFrame < 0 || Frame < _ScanFrame || Frame - _ScanFrame >= THREAT_SCAN_FRAMES || Gathered_Slots_Moved()) {
		Scan();
	}

	int count = 0;
	for (CandidateEntry const & candidate : _Candidates) {
		if (count >= THREAT_MAX_ATTACK_LINES) {
			break;
		}
		if (candidate.Index >= Technos.Count() || Technos[candidate.Index] != candidate.Attacker) {
			continue;
		}
		TechnoClass const * attacker = candidate.Attacker;
		if (!Is_Enemy_Attacker(attacker)) {
			continue;
		}
		BuildingClass const * target = Threatened_Structure(attacker);
		if (target == NULL) {
			continue;
		}
		SensorCoverType const cover = Sensor_Cover(attacker->Center_Coord());
		if (cover == COVER_NONE) {
			continue;
		}
		int on_target = 0;
		for (int index = 0; index < count; index++) {
			if (threats[index].Target == target) {
				on_target++;
			}
		}
		if (on_target >= THREAT_MAX_PER_TARGET) {
			continue;
		}
		threats[count++] = ThreatEntry{attacker, target, Coord(), Concealed_From_Player(attacker) && cover != COVER_CLOAKED, on_target};
	}

	for (CandidateEntry const & candidate : _Approaches) {
		if (count >= THREAT_MAX_LINES) {
			break;
		}
		if (candidate.Index >= Technos.Count() || Technos[candidate.Index] != candidate.Attacker) {
			continue;
		}
		TechnoClass const * mover = candidate.Attacker;
		// Compared before use: while the order stands the gathered destination is still the live one.
		if (Ordered_Destination(mover) != candidate.Destination) {
			continue;
		}
		if (Is_Enemy_Attacker(mover) && Threatened_Structure(mover) != NULL) {
			continue;
		}
		int range = 0;
		SensorCoverType const cover = Sensor_Cover(mover->Center_Coord(), &range);
		if (cover == COVER_NONE || range <= 0) {
			continue;
		}
		Coord const end = Action_Line_Coord(candidate.Destination);
		int on_destination = 0;
		for (int index = 0; index < count; index++) {
			if (threats[index].Target == NULL && threats[index].Destination.As_Cell() == end.As_Cell()) {
				on_destination++;
			}
		}
		if (on_destination >= THREAT_MAX_PER_DESTINATION) {
			continue;
		}
		threats[count++] = ThreatEntry{mover, NULL, end, Concealed_From_Player(mover) && cover != COVER_CLOAKED, on_destination};
	}
	return(count);
}


Coord Fanned_End(Coord const & start, Coord end, int rank)
{
	if (rank <= 0) {
		return(end);
	}
	double const dx = (double)(end.X - start.X);
	double const dy = (double)(end.Y - start.Y);
	double const length = std::sqrt(dx * dx + dy * dy);
	if (length < 1.0) {
		return(end);
	}
	int const shift = ((rank + 1) / 2) * THREAT_FAN_LEPTONS * ((rank & 1) ? 1 : -1);
	end.X += (int)(-dy / length * shift);
	end.Y += (int)(dx / length * shift);
	return(end);
}


bool Blink_On(void)
{
	return(((timeGetTime() / THREAT_BLINK_MS) & 1) == 0);
}


void Draw_Diamond(Coord const & centre, int size, UILineStyleType const & style, int point_size)
{
	Coord const corner[4] = {
		Coord(centre.X + size, centre.Y, centre.Z),
		Coord(centre.X, centre.Y + size, centre.Z),
		Coord(centre.X - size, centre.Y, centre.Z),
		Coord(centre.X, centre.Y - size, centre.Z)
	};
	for (int side = 0; side < 4; side++) {
		Draw_Action_Line_Segment(*CompositeSurface, corner[side], corner[(side + 1) & 3], style, point_size, THREAT_DASH_LENGTH, 0, THREAT_LINE_ALPHA);
	}
}


/*
 * An approach: a thin line of long, faint dashes from the mover to its destination, and a small
 * diamond on the destination drawn once per cell. When every mover sent to that cell is hidden
 * the diamond blinks and no line is drawn, so nothing tells where they are.
 */
void Draw_Approach(ThreatEntry const (&threats)[THREAT_MAX_LINES], int count, int index, UILineStyleType style, bool blink)
{
	ThreatEntry const & threat = threats[index];
	style.IsThick = false;
	if (!threat.Hidden) {
		style.IsDashed = true;
		Coord const start = threat.Attacker->Center_Coord();
		if (Distance(start, threat.Destination) >= CELL_LEPTON_W) {
			Draw_Action_Line_Segment(*CompositeSurface, Action_Spot_Middle(threat.Attacker, start), Action_Spot(Fanned_End(start, threat.Destination, threat.Rank)), style, 1, APPROACH_DASH_LENGTH, APPROACH_DASH_MS, APPROACH_LINE_ALPHA);
		}
	}

	bool all_hidden = threat.Hidden;
	for (int other = 0; other < count; other++) {
		if (other == index || threats[other].Target != NULL || threats[other].Destination.As_Cell() != threat.Destination.As_Cell()) {
			continue;
		}
		if (other < index) {
			return;
		}
		all_hidden = all_hidden && threats[other].Hidden;
	}
	if (all_hidden && !blink) {
		return;
	}
	style.IsDashed = false;
	Draw_Diamond(threat.Destination, APPROACH_MARK_LEPTONS, style, 1);
}


Coord Threat_End_Coord(ThreatEntry const & threat)
{
	return(threat.Target != NULL ? threat.Target->Center_Coord() : threat.Destination);
}

}


void ThreatSensor_Draw_Lines(void)
{
	ThreatEntry threats[THREAT_MAX_LINES];
	int const count = Collect_Threats(threats);
	if (count == 0 || CompositeSurface == NULL || TacticalMap == NULL) {
		return;
	}

	bool const blink = Blink_On();
	for (int index = 0; index < count; index++) {
		ThreatEntry const & threat = threats[index];
		UILineStyleType style = UIControls.Target_Line_Style();
		style.Color = threat.Attacker->House->RemapColorRGB;

		if (threat.Target == NULL) {
			Draw_Approach(threats, count, index, style, blink);
			continue;
		}
		if (!threat.Hidden) {
			style.IsDashed = true;
			Coord const start = threat.Attacker->Turret_Coord();
			Coord const end = Fanned_End(start, Action_Line_Coord(threat.Target), threat.Rank);
			Draw_Action_Line_Segment(*CompositeSurface, Action_Spot_Middle(threat.Attacker, start), Action_Spot(end), style, 3, THREAT_DASH_LENGTH, THREAT_DASH_MS, THREAT_LINE_ALPHA);
			continue;
		}

		// Something hidden attacks this structure: a blinking box on it, once, and no origin.
		bool shown = false;
		for (int other = 0; other < index; other++) {
			if (threats[other].Hidden && threats[other].Target == threat.Target) {
				shown = true;
			}
		}
		if (shown || !blink) {
			continue;
		}
		style.IsDashed = false;
		Draw_Diamond(Action_Line_Coord(threat.Target), THREAT_BOX_LEPTONS, style, 3);
	}
}


void ThreatSensor_Radar_Process(void)
{
	for (Point2D const & point : _RadarPixels) {
		Map.Radar_Pixel(point);
	}
	_RadarPixels.clear();

	// The radar only redraws, and so only draws the marks, when a pixel is queued.
	if (PlayerPtr == NULL || Map.RadarSurface == NULL || !Map.Is_Radar_Tactical()) {
		return;
	}
	ThreatEntry threats[THREAT_MAX_LINES];
	int const count = Collect_Threats(threats);
	for (int index = 0; index < count; index++) {
		Map.Radar_Pixel(Map.Coord_To_Radar_Pixel(Threat_End_Coord(threats[index]), false));
		if (!threats[index].Hidden) {
			Map.Radar_Pixel(Map.Coord_To_Radar_Pixel(threats[index].Attacker->Center_Coord(), false));
		}
	}
}


void ThreatSensor_Radar_Draw(Rect const & radar_rect)
{
	if (PlayerPtr == NULL || Map.RadarSurface == NULL || !Map.Is_Radar_Tactical()) {
		return;
	}
	ThreatEntry threats[THREAT_MAX_LINES];
	int const count = Collect_Threats(threats);
	if (count == 0) {
		return;
	}

	Rect const bounds = Map.RadarSurface->Get_Rect();
	auto plot = [&](int x, int y, int color) {
		Point2D const point(x, y);
		if (!bounds.Is_Point_Within(point)) {
			return;
		}
		Map.RadarSurface->Put_Pixel(point, color);
		_RadarPixels.push_back(point);
		Map.LastDrawRect = Intersect(Union(Map.LastDrawRect, Rect(x, y, 1, 1) + radar_rect.Top_Left()), radar_rect);
	};
	auto cross = [&](Point2D const & centre, int color) {
		plot(centre.X, centre.Y, color);
		plot(centre.X - 1, centre.Y, color);
		plot(centre.X + 1, centre.Y, color);
		plot(centre.X, centre.Y - 1, color);
		plot(centre.X, centre.Y + 1, color);
	};
	// An approach: a dot on the mover and a small x in its colour on the destination.
	auto saltire = [&](Point2D const & centre, int color) {
		plot(centre.X, centre.Y, color);
		plot(centre.X - 1, centre.Y - 1, color);
		plot(centre.X + 1, centre.Y - 1, color);
		plot(centre.X - 1, centre.Y + 1, color);
		plot(centre.X + 1, centre.Y + 1, color);
	};

	bool const blink = Blink_On();
	int const target_color = blink ? DSurface::Build_Hicolor_Pixel(255, 64, 64) : DSurface::Build_Hicolor_Pixel(255, 255, 255);
	for (int index = 0; index < count; index++) {
		ThreatEntry const & threat = threats[index];
		RGBClass const & owner = threat.Attacker->House->RemapColorRGB;
		int const owner_color = DSurface::Build_Hicolor_Pixel(owner.Get_Red(), owner.Get_Green(), owner.Get_Blue());
		Point2D const origin = Map.Coord_To_Radar_Pixel(threat.Attacker->Center_Coord(), false);
		if (threat.Target == NULL) {
			if (!threat.Hidden) {
				plot(origin.X, origin.Y, owner_color);
			}
			if (!threat.Hidden || blink) {
				saltire(Map.Coord_To_Radar_Pixel(threat.Destination, false), owner_color);
			}
			continue;
		}
		if (!threat.Hidden) {
			cross(origin, owner_color);
		}
		cross(Map.Coord_To_Radar_Pixel(threat.Target->Center_Coord(), false), target_color);
	}
}


void ThreatSensor_Note_Capture(BuildingClass const * building, HouseClass const * from, HouseClass const * to)
{
	if (building == NULL || PlayerPtr == NULL || PlayerPtr->IsObserver || !building->Class->IsThreatSensor) {
		return;
	}
	char const * text = NULL;
	if (to == PlayerPtr) {
		text = building->Class->ThreatSensorApproachRange > 0
			? "Threat sensor online: enemy attacks on your structures and units sent toward them are shown."
			: "Threat sensor online: enemy attacks on your structures are shown.";
	} else if (from == PlayerPtr) {
		text = "Threat sensor lost.";
	}
	if (text != NULL) {
		Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
}


char const * ThreatSensor_Help_Text(BuildingClass const * building, char const * name)
{
	if (building == NULL || name == NULL || Sensor_Type(building) == NULL) {
		return(NULL);
	}
	if (!Is_Friendly_Player_House(building->House) || Sensor_Online(building)) {
		return(NULL);
	}
	static char _text[96];
	std::snprintf(_text, sizeof(_text), "%s (offline)", name);
	return(_text);
}
