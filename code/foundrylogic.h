#pragma once

#include "buildqueue.h"
#include "house.hh"
#include "rtti.hh"
#include "side.hh"

#include <algorithm>

class BuildingClass;
class FactoryClass;
class HouseClass;
class ShapeSet;
class TechnoClass;
class TechnoTypeClass;

namespace ProductionFaction {

constexpr int GDI = 1 << HOUSE_GOOD;
constexpr int NOD = 1 << HOUSE_BAD;


constexpr bool Shared(int owners)
{
	return (owners & (GDI | NOD)) == (GDI | NOD);
}


constexpr HousesType Producer(int owners, HousesType act_like)
{
	switch (owners & (GDI | NOD)) {
		case GDI: return HOUSE_GOOD;
		case NOD: return HOUSE_BAD;
		case GDI | NOD: return act_like;
		default: return HOUSE_NONE;
	}
}


constexpr HousesType Product(int owners, HousesType producer, HousesType fallback)
{
	if (producer == HOUSE_GOOD && (owners & GDI)) return HOUSE_GOOD;
	if (producer == HOUSE_BAD && (owners & NOD)) return HOUSE_BAD;
	return fallback;
}


constexpr int Priority(HousesType producer, HousesType house, bool primary, bool selected)
{
	return selected ? 3 : primary ? 2 : producer == house ? 1 : 0;
}


constexpr bool Nod_Look(HousesType act_like, bool owner_nod)
{
	return act_like == HOUSE_BAD || (act_like == HOUSE_NONE && owner_nod);
}


constexpr int Queue_Kind(RTTIType rtti)
{
	switch (rtti) {
		case RTTI_BUILDING:
		case RTTI_BUILDINGTYPE: return BuildQueue::KIND_STRUCTURE;
		case RTTI_INFANTRY:
		case RTTI_INFANTRYTYPE: return BuildQueue::KIND_INFANTRY;
		case RTTI_UNIT:
		case RTTI_UNITTYPE: return BuildQueue::KIND_UNIT;
		case RTTI_AIRCRAFT:
		case RTTI_AIRCRAFTTYPE: return BuildQueue::KIND_AIRCRAFT;
		default: return -1;
	}
}


constexpr bool Uses_Per_Factory_Queue(bool has_build_queues, RTTIType to_build)
{
	return has_build_queues && BuildQueue::Per_Factory(Queue_Kind(to_build));
}


constexpr HousesType House_Origin(HousesType house_type, SideType side, bool neutral_or_special_name, HousesType act_like)
{
	if (house_type == HOUSE_MUTANT || side == SIDE_MUTANT) return HOUSE_MUTANT;
	if (house_type == HOUSE_NEUTRAL || side == SIDE_CIVILIAN || neutral_or_special_name) return HOUSE_NEUTRAL;
	if (act_like == HOUSE_GOOD || act_like == HOUSE_BAD) return act_like;
	if (house_type == HOUSE_BAD || side == SIDE_NOD) return HOUSE_BAD;
	if (house_type == HOUSE_GOOD || side == SIDE_GDI) return HOUSE_GOOD;
	return act_like != HOUSE_NONE ? act_like : house_type;
}


constexpr HousesType Object_Origin(HousesType act_like, bool captured, HousesType house_origin)
{
	if (!captured && (house_origin == HOUSE_NEUTRAL || house_origin == HOUSE_MUTANT)) {
		return house_origin;
	}
	return act_like != HOUSE_NONE ? act_like : house_origin;
}


constexpr bool Nod_Cameo_Decision(int owners, bool definitive, HousesType act_like, bool owner_nod)
{
	if (definitive && !Shared(owners)) {
		HousesType const own = Producer(owners, HOUSE_NONE);
		if (own != HOUSE_NONE) return own == HOUSE_BAD;
	}
	return Nod_Look(act_like, owner_nod);
}


BuildingClass * Active(TechnoTypeClass const & type, HouseClass const & house);
HousesType House_Origin(HouseClass const * house);
HousesType Producer_Origin(BuildingClass const & producer);
HousesType Factory_Origin(FactoryClass & factory);
void Inherit(TechnoClass & object, BuildingClass const & producer);
bool Nod_Cameo(TechnoTypeClass const & type, HouseClass const * house);
bool Nod_Cameo_For_Look(TechnoTypeClass const & type, HousesType act_like, HouseClass const * house);
bool Nod_Cameo_For_Object(TechnoClass const & object);
bool Nod_Look(HousesType act_like, HouseClass const * house);

}

ShapeSet const * Sidebar_Cameo_Resolved(TechnoTypeClass const * obj, bool is_nod);
ShapeSet const * Sidebar_Cameo_For_Look(TechnoTypeClass const * obj, HousesType act_like, HouseClass const * house);
ShapeSet const * Sidebar_Cameo_For_Object(TechnoClass const * object);

namespace FoundryLogic {

constexpr bool Use_Foundry(bool gdi, bool nod, bool other)
{
	return gdi && !nod && !other;
}


constexpr int PARKED = 0;
constexpr int FIRST = 1;
constexpr int STORED = 27;
constexpr int POSES = STORED + 1;
constexpr int PORTAL = 2 * POSES;
constexpr int TRANSFER = 15;

constexpr bool Body_Pair(bool field_harv, bool empty_horv, bool primary, bool voxels)
{
	return empty_horv ? field_harv && voxels : primary;
}


// The cab comes to rest before the carriages disappear behind the portal.
constexpr int Cab_Travel(int frame)
{
	return std::clamp(frame - FIRST, 0, 8) / 2;
}


constexpr bool Use_Empty_Body(int frame, bool matched)
{
	return frame == PARKED || (frame >= TRANSFER && matched);
}


// The stock chute runs from stage zero to four and back. Its saved timer supplies the in-between poses.
constexpr int Loader_Frame(int stage, int rate, int remaining, bool returning)
{
	int const period = std::clamp(rate, 1, 65535);
	int const elapsed = period - std::clamp(remaining, 0, period);
	int const ticks = std::clamp(stage, 0, 4) * period + (returning ? -elapsed : elapsed);
	int const end = 4 * period;
	return FIRST + ((STORED - FIRST) * std::clamp(ticks, 0, end) + end / 2) / end;
}


// How far in the chute is, 0 to 1, in a picture that is behind the tick by this part of one.
constexpr float Loader_Share(int stage, int rate, int remaining, float behind, bool returning)
{
	int const period = std::clamp(rate, 1, 65535);
	float const elapsed = float(period - std::clamp(remaining, 0, period)) - behind;
	float const ticks = float(std::clamp(stage, 0, 4) * period) + (returning ? -elapsed : elapsed);
	return std::clamp(ticks / float(4 * period), 0.0f, 1.0f);
}

}
