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

Pictures const * Select(BuildingTypeClass const * type, HouseClass const * house);
bool Replaces(BuildingClass const * building, char const * name);
bool Stock_Animation(char const * name);
bool At_Bay(UnitClass const & truck);
int Truck_Frame(UnitClass const & truck);

}
