/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "wildlife.h"
#include "_map.h"
#include "_rules.h"
#include "ambience.h"
#include "building.h"
#include "carpath.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "dbgprint.h"
#include "ebolt.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "habitatmap.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "map.h"
#include "mapgen.h"
#include "particle.h"
#include "partsys.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "sound.h"
#include "techno.h"
#include "techtype.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"
#include "worlddom.h"

#include <algorithm>
#include <iterator>
#include <cstdint>
#include <optional>
#include <vector>


namespace {

using WildRules::Traits;

constexpr int LOOK_FRAMES = 8;							// An animal looks round this often, each in its own frame.
constexpr int CHECK_FRAMES = 20 * TICKS_PER_SECOND;		// The director's rounds.
constexpr int FILL_FRAME = 2;							// The first one, when the players' units stand on the map.
constexpr int RETURN_CHANCE = 25;						// Percent chance that a round replaces a pack.
constexpr int STANDING_ANIMALS = 18;					// The rest of MAX_ANIMALS is kept for a storm.
constexpr int ROAM_CELLS = 8;							// How far from its den an animal strays by itself.
constexpr int ROAM_CHANCE = 4;							// Percent chance of a stroll at each look.
constexpr int DETOUR_CELLS = 4;							// How far beyond the prey a way to it may lead.

bool _IsRunning = false;		// The director works in this match.
bool _IsFilled = false;
int _Strength = 0;
int _StormStart = -1;			// Frame the present ion storm broke out.


Traits const & Traits_Of(FootClass const & animal)
{
	return(animal.TClass->WildTraits);
}


bool Is_Dying(FootClass const & foot)
{
	return(foot.Strength <= 0 || (foot.RTTI == RTTI_UNIT && static_cast<UnitClass const &>(foot).DeathCounter >= 0));
}


int Cells_Apart(Cell const & a, Cell const & b)
{
	return(std::max(std::abs(a.X - b.X), std::abs(a.Y - b.Y)));
}


bool Is_Within(Coord const & a, Coord const & b, int cells)
{
	std::int64_t const x = a.X - b.X;
	std::int64_t const y = a.Y - b.Y;
	std::int64_t const reach = cells * CELL_LEPTON + CELL_LEPTON / 2;
	return(x * x + y * y <= reach * reach);
}


bool Is_Player(HouseClass const * house)
{
	return(house != NULL && house->Class != NULL && !house->Class->IsMultiplayPassive && !house->IsObserver);
}


// Only a floating vehicle is carried by the wind and sinks after the storm (LevitateLocomotionClass::Wind_AI). Of any
// other type with WildBehavior=Drift the lock disposes, as its habitat ends with the storm.
bool Rides_Wind(FootClass const & animal)
{
	return(Traits_Of(animal).Behavior == WildRules::BEHAVIOR_DRIFT && animal.RTTI == RTTI_UNIT && animal.TClass->Locomotor == CLSID_LevitateLocomotion);
}


void Set_Hiding(FootClass & animal, bool hide)
{
	if (animal.RTTI == RTTI_UNIT) {
		static_cast<UnitClass &>(animal).IsToHide = hide && static_cast<UnitClass &>(animal).Class->HideFrames > 0;
	}
}


bool Is_Up(FootClass const & animal)
{
	return(animal.RTTI != RTTI_UNIT || static_cast<UnitClass const &>(animal).HideDepth == 0);
}


// Something on the ground or the water that this animal takes for prey, wherever it stands.
bool Is_Prey(FootClass const & animal, FootClass const & other)
{
	if (!other.IsActive || other.IsInLimbo || Is_Dying(other) || other.RTTI == RTTI_AIRCRAFT || other.TClass->HabitatTerms.IsLocked) {
		return(false);
	}
	if (!Is_Player(other.House) || animal.House->Is_Ally(other.House) || other.IsOnBridge || other.In_Air() || !other.Not_Underground()) {
		return(false);
	}
	if (other.Visual_Character(true, animal.House) == VISUAL_HIDDEN) {
		return(false);
	}
	if (Traits_Of(animal).IsWaterHunter) {
		return(other.RTTI == RTTI_UNIT && other.Get_Cell_Ptr()->Land_Type() == LAND_WATER);
	}
	return(true);
}


bool Makes_Noise(FootClass const & other)
{
	return(other.Arm != 0 || (other.Locomotion != NULL && other.Locomotion->Is_Moving_Now()));
}


/// <param name="must_reach">Only prey it can hit from where it stands or walk to without leaving its habitat.</param>
/// <param name="present">This one comes first as long as it qualifies.</param>
FootClass * Nearest_Prey(FootClass & animal, int cells, bool by_ear, bool must_reach, AbstractClass const * present = NULL)
{
	std::optional<Habitat::Territory> ground;
	FootClass * best = NULL;
	int best_distance = 0;
	Coord const here = animal.Center_Coord();
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * const other = Feet[index];
		if (other == NULL || !Is_Within(here, other->Center_Coord(), cells) || !Is_Prey(animal, *other)) continue;
		if (by_ear && !Makes_Noise(*other)) continue;
		if (!Habitat::Can_Hunt(animal, other)) continue;
		if (must_reach && !Habitat::Is_In_Range(animal, other)) {
			if (!ground) ground.emplace(animal, animal.PositionCell, cells + DETOUR_CELLS);
			if (!ground->Touches(other->PositionCell)) continue;
		}
		if (other == present) {
			return(other);
		}
		int const distance = animal.Distance_To(other);
		if (best == NULL || distance < best_distance) {
			best = other;
			best_distance = distance;
		}
	}
	return(best);
}


void Stand_Down(FootClass & animal)
{
	animal.Assign_Target(NULL);
	animal.Assign_Destination(NULL);
	animal.Assign_Mission(MISSION_GUARD);
}


void Go_For(FootClass & animal, TechnoClass & prey)
{
	if (animal.TarCom != &prey) {
		animal.Assign_Target(&prey);
	}
	if (animal.TarCom != NULL && animal.Mission != MISSION_ATTACK && animal.MissionQueue != MISSION_ATTACK) {
		animal.Assign_Mission(MISSION_ATTACK);
	}
}


void Face(FootClass & animal, Coord const & at)
{
	animal.PrimaryFacing.Set_Desired(Direction(animal.Center_Coord(), at));
}


// Its own attack: rearms, plays the attack frames and sounds like the weapon, whatever it hits.
void Begin_Attack(FootClass & animal, WeaponTypeClass const & weapon)
{
	animal.Arm = std::max(1, weapon.ROF);
	if (animal.RTTI == RTTI_UNIT) {
		UnitClass & unit = static_cast<UnitClass &>(animal);
		if (unit.Class->FiringFrames > 0) {
			unit.FiringSyncDelay = 2 * unit.Class->FiringFrames - 1;
		}
	}
	if (weapon.Sound.Count() > 0) {
		Sound_Effect((VocType)weapon.Sound.Pick(Scen->RandomNumber), animal.Center_Coord(), WORLD_LIFEFORM, weapon.Name());
	}
}


void Hit(FootClass & animal, TechnoClass & victim, WeaponTypeClass const & weapon, int damage)
{
	if (weapon.IsElectricBolt) {
		EBoltDrawClass::Create(animal.Center_Coord(), victim.Center_Coord(), 0, weapon);
	}
	if (damage > 0) {
		victim.Take_Damage(damage, 0, weapon.WarheadPtr, &animal);
	}
}


// Strays a little, and goes back when it has come too far from its den.
void Roam(FootClass & animal, int cells)
{
	if (animal.NavCom != NULL || animal.TarCom != NULL || animal.HabitatHome == Cell(0, 0)) {
		return;
	}
	if (Cells_Apart(animal.PositionCell, animal.HabitatHome) > cells) {
		Habitat::Go_Home(animal);
		return;
	}
	if (!Percent_Chance(ROAM_CHANCE)) {
		return;
	}
	CarPath::Vec2 const direction = CarPath::Unit_Of(Random_Pick(0, 65535));
	int const radius = Random_Pick(1, cells);
	auto const offset = [radius](int axis) {
		int const distance = (std::abs(axis) * radius + (1 << (CarPath::UNIT_Q - 1))) >> CarPath::UNIT_Q;
		return(axis < 0 ? -distance : distance);
	};
	int const x = offset(direction.X);
	int const y = offset(direction.Y);
	Habitat::Territory const ground(animal, animal.HabitatHome, cells + 2);
	Cell const goal = Habitat::Nearest(*animal.TClass, Cell(animal.HabitatHome.X + x, animal.HabitatHome.Y + y), 1, &ground);
	if (goal != CELL_NONE && goal != animal.PositionCell) {
		animal.Assign_Mission(MISSION_MOVE);
		animal.Assign_Destination(&Map[goal]);
	}
}


// Floating animals can share a cell. The younger one looks for a place of its own.
void Keep_Apart(FootClass & animal)
{
	if (animal.NavCom != NULL) {
		return;
	}
	bool is_crowded = false;
	for (int index = 0; index < Units.Count() && !is_crowded; index++) {
		UnitClass const * const other = Units[index];
		is_crowded = other != NULL && other->TClass == animal.TClass && other->IsActive && !other->IsInLimbo && other->PositionCell == animal.PositionCell
			&& other->Fetch_ID() < animal.Fetch_ID();
	}
	unsigned const start = unsigned(animal.Fetch_ID()) * 5u + unsigned(Frame / LOOK_FRAMES);
	for (int turn = 0; is_crowded && turn < 8; turn++) {
		FacingType const facing = FacingType((start + 3u * turn) & 7u);
		WildRules::Step const step = WildRules::Facing_Step(facing);
		Cell const cell(animal.PositionCell.X + step.X, animal.PositionCell.Y + step.Y);
		if (Map.In_Radar(cell) && animal.Can_Enter_Cell(&Map[cell], facing, animal.Get_Cell_Height()) == MOVE_OK && Map[cell].Cell_Solid_Occupier() == NULL) {
			animal.Assign_Target(NULL);
			animal.Assign_Mission(MISSION_MOVE);
			animal.Assign_Destination(&Map[cell]);
			return;
		}
	}
}


bool Conducts(Cell const & cell)
{
	return(Map.In_Radar(cell) && (Habitat::Kinds_At(cell).Kinds & Habitat::KIND_WATER) && Map[cell].Land_Type() == LAND_WATER);
}


// How far a shock from an animal runs through the water round it.
class ShockField {

	public:
		ShockField(Cell const & middle, int radius) :
			Middle(middle),
			Radius(radius)
		{
			int const width = 2 * radius + 1;
			std::vector<bool> water(std::size_t(width) * std::size_t(width));
			for (int y = 0; y < width; y++) {
				for (int x = 0; x < width; x++) {
					water[std::size_t(y) * width + x] = Conducts(Cell(middle.X + x - radius, middle.Y + y - radius));
				}
			}
			Steps = WildRules::Conduct(water, radius);
		}

		/// Steps through water to this cell; -1 where the shock does not get.
		int Steps_To(Cell const & cell) const
		{
			int const x = cell.X - Middle.X + Radius;
			int const y = cell.Y - Middle.Y + Radius;
			int const width = 2 * Radius + 1;
			return((x < 0 || y < 0 || x >= width || y >= width) ? -1 : Steps[std::size_t(y) * width + x]);
		}

	private:
		Cell Middle;
		int Radius;
		std::vector<int> Steps;
};


void Shock_AI(FootClass & animal, Traits const & traits, WeaponTypeClass const * weapon)
{
	// Prey on land is no prey: the shock would never get there, and the animal would wait at the shore.
	std::optional<ShockField> water;
	std::optional<Habitat::Territory> ground;
	FootClass * prey = NULL;
	int prey_distance = 0;
	bool is_near = false;
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * const other = Feet[index];
		if (other == NULL || !Is_Within(animal.Center_Coord(), other->Center_Coord(), traits.Sense + 2) || !Is_Prey(animal, *other)) continue;
		if (!water) water.emplace(animal.PositionCell, traits.Sense + 2);
		int const steps = water->Steps_To(other->PositionCell);
		if (steps < 0) continue;
		if (!ground) ground.emplace(animal, animal.PositionCell, traits.Sense + 2 + DETOUR_CELLS);
		bool const is_reached = ground->Touches(other->PositionCell);
		if (steps > traits.Sense && !is_reached) continue;
		int const distance = animal.Distance_To(other);
		if (prey == NULL || distance < prey_distance) {
			prey = other;
			prey_distance = distance;
			// The locomotor steers for the target; two cells away is close enough for the shock.
			is_near = !is_reached || Cells_Apart(animal.PositionCell, other->PositionCell) <= std::min(2, traits.Sense);
		}
	}
	if (prey == NULL) {
		animal.Assign_Target(NULL);
		Keep_Apart(animal);
		Roam(animal, ROAM_CELLS);
		return;
	}
	if (is_near) {
		animal.Assign_Target(NULL);
		Keep_Apart(animal);
	} else if (animal.TarCom != prey) {
		animal.Assign_Destination(NULL);
		animal.Assign_Target(prey);
	}
	if (weapon == NULL || animal.Arm != 0) {
		return;
	}

	struct Victim { FootClass * Foot; int Steps; };
	std::vector<Victim> victims;
	bool is_player_hit = false;
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * const other = Feet[index];
		if (other == NULL || !other->IsActive || other->IsInLimbo || Is_Dying(*other) || other->TClass->HabitatTerms.IsLocked) continue;
		if (other->RTTI == RTTI_AIRCRAFT || other->IsOnBridge || other->In_Air() || !other->Not_Underground() || animal.House->Is_Ally(other->House)) continue;
		int const steps = water->Steps_To(other->PositionCell);
		if (steps < 0 || steps > traits.Sense) continue;
		victims.push_back({ other, steps });
		is_player_hit = is_player_hit || Is_Player(other->House);
	}
	if (!is_player_hit) {
		return;
	}
	Face(animal, prey->Center_Coord());
	Begin_Attack(animal, *weapon);
	for (Victim const & victim : victims) {
		if (victim.Foot->IsActive && !victim.Foot->IsInLimbo && !Is_Dying(*victim.Foot)) {
			Hit(animal, *victim.Foot, *weapon, WildRules::Shock_Damage(weapon->Attack, victim.Steps));
		}
	}
}


void Sting_AI(FootClass & animal, Traits const & traits, WeaponTypeClass const * weapon)
{
	Keep_Apart(animal);
	Roam(animal, ROAM_CELLS / 2);
	if (weapon == NULL || animal.Arm != 0) {
		return;
	}
	std::vector<FootClass *> victims;
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * const other = Feet[index];
		if (other != NULL && Is_Prey(animal, *other) && Cells_Apart(other->PositionCell, animal.PositionCell) <= traits.Sense) {
			victims.push_back(other);
		}
	}
	if (victims.empty()) {
		return;
	}
	Face(animal, victims.front()->Center_Coord());
	Begin_Attack(animal, *weapon);
	for (FootClass * const victim : victims) {
		if (victim->IsActive && !victim->IsInLimbo && !Is_Dying(*victim)) {
			victim->WildSlowUntil = (int)Frame + traits.SlowTime * TICKS_PER_SECOND;
			victim->WildSlowPercent = traits.Slow;
			Hit(animal, *victim, *weapon, weapon->Attack);
		}
	}
}


void Ambush_AI(FootClass & animal, Traits const & traits)
{
	bool const is_hidden = Wildlife::Is_Hidden(&animal);
	if (is_hidden) {
		animal.Unselect();
		for (int index = 0; index < Technos.Count(); index++) {
			if (Technos[index] != NULL && Technos[index]->TarCom == &animal) {
				Technos[index]->Assign_Target(NULL);
			}
		}
	}

	// Once up it goes on for prey that draws back a little.
	FootClass * const prey = Nearest_Prey(animal, traits.Sense + (Is_Up(animal) ? 2 : 0), false, true);
	if (prey != NULL) {
		if (is_hidden) {
			DebugString("[WILDLIFE] %s %d comes up, frame %d\n", animal.TClass->Name(), animal.Fetch_ID(), (int)Frame);
		}
		animal.WildQuiet = 0;
		Set_Hiding(animal, false);
		if (Is_Up(animal)) {
			Go_For(animal, *prey);
		}
		return;
	}

	if (animal.TarCom != NULL) {
		Stand_Down(animal);
	}
	animal.WildQuiet = std::min(animal.WildQuiet + LOOK_FRAMES, 30000);
	if (animal.WildQuiet >= traits.Quiet * TICKS_PER_SECOND && Is_Up(animal) && !animal.Locomotion->Is_Moving()) {
		if (animal.RTTI == RTTI_UNIT && !static_cast<UnitClass &>(animal).IsToHide) {
			DebugString("[WILDLIFE] %s %d hides, frame %d\n", animal.TClass->Name(), animal.Fetch_ID(), (int)Frame);
		}
		Set_Hiding(animal, true);
	}
}


void Rod_AI(FootClass & animal, Traits const & traits, WeaponTypeClass const * weapon)
{
	bool const is_storm = IonStormClass::Is_Ion_Storm_Active();
	Set_Hiding(animal, !is_storm);
	if (!is_storm) {
		animal.WildStrikes = 0;
		return;
	}
	if (weapon == NULL || traits.RodStrikes <= 0 || animal.WildStrikes < traits.RodStrikes || !Is_Up(animal)) {
		return;
	}
	FootClass * const prey = Nearest_Prey(animal, traits.Sense, false, false);
	if (prey != NULL) {
		DebugString("[WILDLIFE] %s %d discharges at %s %d, frame %d\n", animal.TClass->Name(), animal.Fetch_ID(), prey->TClass->Name(), prey->Fetch_ID(), (int)Frame);
		animal.WildStrikes = 0;
		Face(animal, prey->Center_Coord());
		Begin_Attack(animal, *weapon);
		Hit(animal, *prey, *weapon, weapon->Attack);
	}
}


void Pack_AI(FootClass & animal, Traits const & traits)
{
	bool const is_hurt = traits.Flee > 0 && animal.Strength * 100 <= animal.TClass->MaxStrength * traits.Flee;
	if (is_hurt && !animal.WildIsFleeing) {
		animal.WildIsFleeing = true;
		Stand_Down(animal);
		Habitat::Go_Home(animal);
		return;
	}
	animal.WildIsFleeing = is_hurt;

	// A hurt one keeps to its den and only defends that.
	int const cells = is_hurt ? 2 : traits.Sense;
	if (is_hurt && Cells_Apart(animal.PositionCell, animal.HabitatHome) > 2) {
		if (animal.NavCom == NULL) {
			Habitat::Go_Home(animal);
		}
		return;
	}

	FootClass * const heard = Nearest_Prey(animal, cells, true, true, animal.TarCom);
	if (heard != NULL) {
		animal.WildQuiet = 0;
		Go_For(animal, *heard);
		return;
	}
	animal.WildQuiet = std::min(animal.WildQuiet + LOOK_FRAMES, 30000);
	if (animal.TarCom != NULL) {
		if (animal.WildQuiet >= traits.Quiet * TICKS_PER_SECOND) {
			Stand_Down(animal);
		}
		return;
	}
	Roam(animal, ROAM_CELLS);
}


int Alive(TechnoTypeClass const & type)
{
	int count = 0;
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass const * const foot = Feet[index];
		count += foot != NULL && foot->TClass == &type && foot->IsActive && !foot->IsInLimbo && !Is_Dying(*foot);
	}
	return(count);
}


HouseClass * Wild_House(void)
{
	return(House_From_HousesType(HouseTypeClass::From_Name("Neutral")));
}


FootClass * Put(TechnoTypeClass const & type, Cell const & cell)
{
	HouseClass * const house = Wild_House();
	if (house == NULL) {
		return(NULL);
	}
	FootClass * const animal = static_cast<FootClass *>(type.Create_One_Of(house));
	if (animal == NULL) {
		return(NULL);
	}
	CellClass & ground = Map[cell];
	bool const drifts = type.WildTraits.Behavior == WildRules::BEHAVIOR_DRIFT;
	if (drifts || (animal->Can_Enter_Cell(&ground, FACING_NONE, -1, NULL, false) == MOVE_OK && ground.Cell_Solid_Occupier() == NULL)) {
		Coord coord(cell, 0);
		coord.Z = Map.Get_Height_GL(coord) + (drifts ? type.WildTraits.Height : 0);
		ScenarioInit++;
		bool const placed = animal->Unlimbo(coord, Dir256(Random_Pick(0, 7) * 32));
		ScenarioInit--;
		if (placed) {
			animal->Assign_Mission(MISSION_GUARD);
			return(animal);
		}
	}
	delete animal;
	return(NULL);
}


// The cells that are too close to a player: near anything a player owns, within its sight, and near a start position.
std::vector<bool> Forbidden_Cells(void)
{
	std::vector<bool> forbidden(std::size_t(MAP_CELL_W) * std::size_t(MAP_CELL_H));
	auto const mark = [&](Cell const & middle, int radius) {
		for (int y = std::max(0, middle.Y - radius); y <= std::min(int(MAP_CELL_H) - 1, middle.Y + radius); y++) {
			for (int x = std::max(0, middle.X - radius); x <= std::min(int(MAP_CELL_W) - 1, middle.X + radius); x++) {
				int const dx = x - middle.X;
				int const dy = y - middle.Y;
				if (dx * dx + dy * dy <= radius * radius) {
					forbidden[std::size_t(y) * MAP_CELL_W + x] = true;
				}
			}
		}
	};
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * const techno = Technos[index];
		if (techno != NULL && techno->IsActive && !techno->IsInLimbo && Is_Player(techno->House)) {
			mark(techno->Center_Coord().As_Cell(), std::max(WildRules::MIN_DISTANCE, std::min(techno->TClass->SightRange, 20) + 1));
		}
	}
	for (int start = 0; start < MAX_START_POSITIONS; start++) {
		Cell const cell = Scen->Get_Waypoint_Cell((WAYPOINT)start);
		if (cell != CELL_NONE && cell != Cell(0, 0)) {
			mark(cell, WildRules::START_DISTANCE);
		}
	}
	return(forbidden);
}


int Put_Pack(TechnoTypeClass const & type, int number, std::vector<bool> const & forbidden)
{
	std::vector<Cell> cells;
	int const side = std::min(Map.PlayRect.Width + Map.PlayRect.Height + 1, int(MAP_CELL_W));
	auto const suits = [&](Cell const & cell) {
		return(cell.X >= 0 && cell.Y >= 0 && cell.X < side && cell.Y < side && !forbidden[std::size_t(cell.Y) * MAP_CELL_W + cell.X]
			&& Habitat::Is_In_Play(cell) && Habitat::Allows(type, Map[cell]));
	};
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			if (suits(Cell(x, y))) cells.push_back(Cell(x, y));
		}
	}
	// Packs of one kind keep apart as far as the map lets them, so that two of a kind that lives alone are not neighbours.
	std::vector<Cell> kin;
	for (int index = 0; index < Feet.Count(); index++) {
		FootClass const * const foot = Feet[index];
		if (foot != NULL && foot->TClass == &type && foot->IsActive && !foot->IsInLimbo && !Is_Dying(*foot)) kin.push_back(foot->Center_Coord().As_Cell());
	}
	for (int distance = WildRules::DEN_DISTANCE; distance >= 6 && !kin.empty(); distance /= 2) {
		std::vector<Cell> apart;
		std::copy_if(cells.begin(), cells.end(), std::back_inserter(apart), [&](Cell const & cell) {
			return(std::none_of(kin.begin(), kin.end(), [&](Cell const & other) {
				return(WildRules::Is_Near(cell.X - other.X, cell.Y - other.Y, distance));
			}));
		});
		if (!apart.empty()) {
			cells = std::move(apart);
			break;
		}
	}
	for (int attempt = 0; attempt < 8 && !cells.empty(); attempt++) {
		Cell const den = cells[Random_Pick(0, int(cells.size()) - 1)];
		FootClass * const first = Put(type, den);
		if (first == NULL) continue;
		int placed = 1;
		for (int ring = 1; ring <= 3 && placed < number; ring++) {
			for (int y = -ring; y <= ring && placed < number; y++) {
				for (int x = -ring; x <= ring && placed < number; x++) {
					Cell const cell(den.X + x, den.Y + y);
					if (std::max(std::abs(x), std::abs(y)) == ring && suits(cell) && Put(type, cell) != NULL) placed++;
				}
			}
		}
		DebugString("[WILDLIFE] %d of %s at %d,%d frame %d\n", placed, type.Name(), den.X, den.Y, (int)Frame);
		return(placed);
	}
	return(0);
}


std::vector<TechnoTypeClass const *> Species(bool of_storm)
{
	std::vector<TechnoTypeClass const *> types;
	auto const add = [&](TechnoTypeClass const * type) {
		if (type->HabitatTerms.IsLocked && type->WildTraits.Max > 0 && (type->WildTraits.Behavior == WildRules::BEHAVIOR_DRIFT) == of_storm) {
			types.push_back(type);
		}
	};
	for (int index = 0; index < UnitTypes.Count(); index++) add(UnitTypes[index]);
	for (int index = 0; index < InfantryTypes.Count(); index++) add(InfantryTypes[index]);
	return(types);
}


std::vector<int> Wanted(std::vector<TechnoTypeClass const *> const & types)
{
	std::vector<int> numbers;
	for (TechnoTypeClass const * const type : types) {
		Traits const & traits = type->WildTraits;
		numbers.push_back(WildRules::Species_Number(Habitat::Count_Cells(type->HabitatTerms), traits.CellsPer, traits.Max, _Strength));
	}
	WildRules::Trim(numbers, STANDING_ANIMALS);
	return(numbers);
}


void Fill(void)
{
	std::vector<TechnoTypeClass const *> const types = Species(false);
	std::vector<int> const wanted = Wanted(types);
	std::vector<bool> const forbidden = Forbidden_Cells();
	for (std::size_t index = 0; index < types.size(); index++) {
		Traits const & traits = types[index]->WildTraits;
		int left = wanted[index];
		DebugString("[WILDLIFE] %s: %d wanted on %d cells\n", types[index]->Name(), left, Habitat::Count_Cells(types[index]->HabitatTerms));
		for (int tries = 0; left > 0 && tries < 8; tries++) {
			int const size = WildRules::Pack_Size(left, traits.PackLow, traits.PackHigh, Random_Pick(traits.PackLow, traits.PackHigh));
			int const placed = size > 0 ? Put_Pack(*types[index], size, forbidden) : 0;
			if (placed == 0) break;
			left -= placed;
		}
	}
}


// One species a round, in turn; a pack that was shot does not come back at once.
void Replace(void)
{
	std::vector<TechnoTypeClass const *> const types = Species(false);
	if (types.empty() || !Percent_Chance(RETURN_CHANCE)) {
		return;
	}
	std::size_t const index = std::size_t(Random_Pick(0, int(types.size()) - 1));
	Traits const & traits = types[index]->WildTraits;
	int const missing = Wanted(types)[index] - Alive(*types[index]);
	int const size = WildRules::Pack_Size(missing, traits.PackLow, traits.PackHigh, Random_Pick(traits.PackLow, traits.PackHigh));
	if (size > 0) {
		Put_Pack(*types[index], size, Forbidden_Cells());
	}
}


// Storm animals come over the edge the wind blows from.
void Bring_Storm_Animals(void)
{
	std::vector<TechnoTypeClass const *> const types = Species(true);
	int all_alive = 0;
	for (TechnoTypeClass const * const type : types) {
		all_alive += Alive(*type);
	}
	for (TechnoTypeClass const * const type : types) {
		int const facing = IonStormClass::Sim_Wind_Direction();
		WildRules::Step const wind = WildRules::Facing_Step(facing);
		std::vector<Cell> edge;
		int const side = std::min(Map.PlayRect.Width + Map.PlayRect.Height + 1, int(MAP_CELL_W));
		for (int y = 0; y < side; y++) {
			for (int x = 0; x < side; x++) {
				if (Map.In_Radar(Cell(x, y)) && !Map.In_Radar(Cell(x - wind.X, y - wind.Y)) && Habitat::Allows(*type, Map[Cell(x, y)])) edge.push_back(Cell(x, y));
			}
		}
		if (edge.empty()) continue;
		Traits const & traits = type->WildTraits;
		int const number = WildRules::Storm_Number(Random_Pick(traits.PackLow, traits.PackHigh), traits.Max, Alive(*type), all_alive, WildRules::MAX_ANIMALS - STANDING_ANIMALS);
		int placed = 0;
		for (int index = 0; index < number; index++) {
			placed += Put(*type, edge[Random_Pick(0, int(edge.size()) - 1)]) != NULL;
		}
		all_alive += placed;
		DebugString("[WILDLIFE] %d of %s come in with the storm, wind %d, frame %d\n", placed, type->Name(), facing, (int)Frame);
	}
}


void Grow_Up(void)
{
	std::vector<UnitClass *> grown;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass * const unit = Units[index];
		if (unit == NULL || !unit->IsActive || unit->IsInLimbo || Is_Dying(*unit)) continue;
		Traits const & traits = unit->TClass->WildTraits;
		if (traits.GrowsInto >= 0 && traits.GrowsInto < UnitTypes.Count()
			&& WildRules::Is_Grown(unit->WildBorn, _StormStart, (int)Frame, traits.GrowAge * TICKS_PER_MINUTE)) {
			grown.push_back(unit);
		}
	}
	for (UnitClass * const unit : grown) {
		UnitTypeClass const & type = *UnitTypes[unit->TClass->WildTraits.GrowsInto];
		if (Alive(type) >= unit->TClass->WildTraits.GrowMax) continue;
		HouseClass * const house = unit->House;
		Coord const at = unit->PositionCoord;
		Dir256 const facing = unit->PrimaryFacing.Current().As_Dir256();
		DebugString("[WILDLIFE] %s %d grows up, frame %d\n", unit->TClass->Name(), unit->Fetch_ID(), (int)Frame);
		unit->Mark(MARK_UP);
		unit->Delete_Me();
		UnitClass * const adult = new UnitClass(&type, house);
		ScenarioInit++;
		bool const placed = adult->Unlimbo(at, facing);
		ScenarioInit--;
		if (placed) {
			adult->Assign_Mission(MISSION_GUARD);
		} else {
			delete adult;
		}
	}
}


void Start_Match(void)
{
	GameModeType const & mode = GameModes::Active();
	_IsFilled = true;
	// Gate ambient Tiberium wildlife on the scenario's unified lifeform flags.
	if (Scen == NULL || !Scen->Allows_Tiberium_Lifeforms()) {
		_Strength = 0;
	} else if (Scen->IsRandom) {
		_Strength = RandomMapGen.SeedData.TiberiumWildlife > 0
			? RandomMapGen.SeedData.TiberiumWildlife
			: WildRules::NORMAL_STRENGTH;
	} else {
		WDTTerritory const * const territory = Session.IsWDT ? WDT_Get_Territory(Session.WDTTerritory) : NULL;
		_Strength = territory == NULL || territory->TiberiumCreatures ? WildRules::NORMAL_STRENGTH : 0;
	}
	_IsRunning = Session.Type != GAME_NORMAL && _Strength > 0 && Habitat::In_Use()
		&& !Horde::Is_Active() && !mode.Horde && !mode.SoleSurvivor && !mode.DiscArena && !mode.DerrickEconomy
		&& stricmp(mode.ID, "MeatGrinder") != 0;
	DebugString("[WILDLIFE] director %s, strength %d\n", _IsRunning ? "on" : "off", _Strength);
	if (_IsRunning) {
		Fill();
	}
}

}


void Wildlife::Enter(FootClass & animal)
{
	WildRules::BehaviorType const behavior = Traits_Of(animal).Behavior;
	animal.WildBorn = (int)Frame;
	animal.WildQuiet = 0;
	animal.WildStrikes = 0;
	animal.WildIsFleeing = false;
	animal.WildIsDrying = false;
	bool const hides = behavior == WildRules::BEHAVIOR_AMBUSH || (behavior == WildRules::BEHAVIOR_ROD && !IonStormClass::Is_Ion_Storm_Active());
	if (hides && animal.RTTI == RTTI_UNIT) {
		UnitClass & unit = static_cast<UnitClass &>(animal);
		unit.IsToHide = unit.Class->HideFrames > 0;
		unit.HideDepth = unit.Class->HideFrames;
	}
}


void Wildlife::AI(FootClass & animal)
{
	Traits const & traits = Traits_Of(animal);
	if (traits.Behavior == WildRules::BEHAVIOR_NONE || animal.IsInLimbo || Is_Dying(animal)) {
		return;
	}
	if (traits.Heal > 0 && Frame % TICKS_PER_SECOND == animal.Fetch_ID() % TICKS_PER_SECOND
		&& animal.Strength < animal.TClass->MaxStrength && Habitat::Kinds_At(animal.PositionCell).FallCells <= WildRules::MIST_CELLS) {
		animal.Strength = std::min<int>(animal.Strength + traits.Heal, animal.TClass->MaxStrength);
	}
	if ((Frame + animal.Fetch_ID()) % LOOK_FRAMES != 0 || animal.Is_Immobilized() || Habitat::Is_In_Pod(animal)) {
		return;
	}
	WeaponTypeClass const * const weapon = animal.Get_Class_Weapon_Data(0)->Weapon;
	switch (traits.Behavior) {
		case WildRules::BEHAVIOR_SHOCK: Shock_AI(animal, traits, weapon); break;
		case WildRules::BEHAVIOR_STING: Sting_AI(animal, traits, weapon); break;
		case WildRules::BEHAVIOR_AMBUSH: Ambush_AI(animal, traits); break;
		case WildRules::BEHAVIOR_ROD: Rod_AI(animal, traits, weapon); break;
		case WildRules::BEHAVIOR_PACK: Pack_AI(animal, traits); break;
		case WildRules::BEHAVIOR_DRIFT: animal.WildIsDrying = animal.WildIsDrying || Wildlife::Is_Drying(animal); break;
		default: break;
	}
}


void Wildlife::Tick(void)
{
	bool const is_storm = IonStormClass::Is_Ion_Storm_Active();
	if (is_storm && _StormStart < 0) {
		_StormStart = (int)Frame;
		if (_IsRunning) {
			Bring_Storm_Animals();
		}
	} else if (!is_storm && _StormStart >= 0) {
		Grow_Up();
		_StormStart = -1;
	}

	if (!_IsFilled && Frame >= FILL_FRAME) {
		Start_Match();
	} else if (_IsRunning && Frame % CHECK_FRAMES == 0) {
		Replace();
	}
}


bool Wildlife::Is_Hidden(ObjectClass const * object)
{
	if (object == NULL || object->RTTI != RTTI_UNIT) {
		return(false);
	}
	UnitClass const & unit = *static_cast<UnitClass const *>(object);
	return(unit.Class->WildTraits.Behavior == WildRules::BEHAVIOR_AMBUSH && unit.DeathCounter < 0 && unit.Is_Hidden_Away());
}


bool Wildlife::Is_Drying(FootClass const & animal)
{
	return(animal.WildIsDrying || (Rides_Wind(animal) && !IonStormClass::Is_Ion_Storm_Active()));
}


bool Wildlife::May_Target(TechnoClass const & hunter, AbstractClass const * target)
{
	if (target != NULL && target->RTTI == RTTI_UNIT && Is_Hidden(static_cast<ObjectClass const *>(target))) {
		return(false);
	}
	if (!hunter.Is_Foot() || target == NULL) {
		return(true);
	}
	FootClass const & animal = static_cast<FootClass const &>(hunter);
	switch (Traits_Of(animal).Behavior) {
		case WildRules::BEHAVIOR_STING:
		case WildRules::BEHAVIOR_DRIFT:
		case WildRules::BEHAVIOR_ROD:
			return(false);
		case WildRules::BEHAVIOR_AMBUSH:
			return(Is_Up(animal));
		case WildRules::BEHAVIOR_PACK:
			return(!animal.WildIsFleeing || Cells_Apart(animal.PositionCell, animal.HabitatHome) <= 2);
		default:
			return(true);
	}
}


bool Wildlife::May_Fire(FootClass const & animal)
{
	switch (Traits_Of(animal).Behavior) {
		case WildRules::BEHAVIOR_NONE:
		case WildRules::BEHAVIOR_PACK:
			return(!animal.TClass->HabitatTerms.IsLocked || !Is_Dying(animal));
		case WildRules::BEHAVIOR_AMBUSH:
			return(Is_Up(animal) && !Is_Dying(animal));
		default:
			return(false);
	}
}


bool Wildlife::Is_Unhurt(FootClass const & animal, TechnoClass const * source)
{
	if (!animal.TClass->HabitatTerms.IsLocked) {
		return(false);
	}
	if (animal.RTTI == RTTI_UNIT && static_cast<UnitClass const &>(animal).DeathCounter >= 0) {
		return(true);
	}
	return(Traits_Of(animal).Behavior == WildRules::BEHAVIOR_ROD && source == NULL && IonStormClass::Is_Ion_Storm_Active() && Is_Up(animal));
}


void Wildlife::On_Killed(FootClass & animal)
{
	Traits const & traits = Traits_Of(animal);
	if (Is_Drying(animal)) {
		return;
	}
	Coord const at = animal.Center_Coord();
	for (int index = 0; index < traits.GasPuffs && GasSystem != NULL; index++) {
		Coord puff(at.X, at.Y, 0);
		if (index > 0) {
			puff.X += Random_Pick(-CELL_LEPTON, (int)CELL_LEPTON);
			puff.Y += Random_Pick(-CELL_LEPTON, (int)CELL_LEPTON);
		}
		if (!Map.In_Radar(puff.As_Cell())) continue;
		puff.Z = Map.Get_Height_GL(puff) + 10;
		GasSystem->Spawn_Held_Particle(puff, puff);
	}
	if (traits.SeedChance > 0 && Map.In_Radar(at.As_Cell()) && Percent_Chance(traits.SeedChance)) {
		Map[at.As_Cell()].Place_Tiberium(TIBERIUM_RIPARIUS, 0);
	}
}


Cell Wildlife::Rod_Cell(Cell const & cell)
{
	UnitClass * best = NULL;
	int best_square = 0;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass * const unit = Units[index];
		Traits const & traits = unit->Class->WildTraits;
		if (traits.Behavior != WildRules::BEHAVIOR_ROD || !unit->IsActive || unit->IsInLimbo || Is_Dying(*unit) || !Is_Up(*unit)) continue;
		int const x = unit->PositionCell.X - cell.X;
		int const y = unit->PositionCell.Y - cell.Y;
		int const square = x * x + y * y;
		if (square <= traits.RodRange * traits.RodRange && (best == NULL || square < best_square)) {
			best = unit;
			best_square = square;
		}
	}
	if (best == NULL) {
		return(cell);
	}
	best->WildStrikes = std::min(best->WildStrikes + 1, 1000);
	DebugString("[WILDLIFE] %s %d draws the lightning from %d,%d, strike %d, frame %d\n", best->TClass->Name(), best->Fetch_ID(), cell.X, cell.Y, best->WildStrikes, (int)Frame);
	return(best->PositionCell);
}


int Wildlife::Slowed_Speed(FootClass const & foot, int speed)
{
	return(foot.WildSlowUntil > (int)Frame ? WildRules::Slowed(speed, foot.WildSlowPercent) : speed);
}


void Wildlife::Reset(void)
{
	_IsRunning = false;
	_IsFilled = false;
	_Strength = 0;
	_StormStart = -1;
}


void Wildlife::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Habitats) {
		if (stream.Is_Loading()) {
			Reset();
			_IsFilled = true;
		}
		return;
	}
	stream.Serialize(_IsRunning);
	stream.Serialize(_IsFilled);
	stream.Serialize(_Strength);
	stream.Serialize(_StormStart);
}


unsigned Wildlife::CRC(void)
{
	return(_IsRunning ? 1u + unsigned(_Strength) * 2u + unsigned(_StormStart + 1) * 256u : 0u);
}
