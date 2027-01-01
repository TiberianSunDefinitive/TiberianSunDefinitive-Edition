#pragma once

class BuildingClass;
class BuildingTypeClass;
class HouseClass;
class ShapeSet;
class UnitClass;

namespace FoundryArt {

struct Pictures {
	ShapeSet const * Body;
	ShapeSet const * Apron;
	ShapeSet const * Buildup;
	ShapeSet const * Loader;
	ShapeSet const * Fans;
};

// Reads the sheets; called while the map loads, so that the first refinery does not stop the match for them.
void Preload(void);
Pictures const * Select(BuildingTypeClass const * type, HouseClass const * house);
Pictures const * Select(BuildingClass const & building);
bool Replaces(BuildingClass const * building, char const * name);
bool Stock_Animation(char const * name);
bool At_Bay(UnitClass const & truck);
int Truck_Frame(UnitClass const & truck);

}
