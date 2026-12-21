#pragma once

class AbstractClass;
class AircraftClass;
class CRCEngine;
class Coord;
class SaveStreamClass;

namespace KamikazeTracker {

void Add(AircraftClass * aircraft, AbstractClass * target, Coord const & initial_coord);
void Remove(AircraftClass const * aircraft);
void AI(void);
void Detach(AbstractClass const * target, bool all);
void Clear(void);
bool Is_Empty(void);
void Serialize(SaveStreamClass & stream);
void Compute_CRC(CRCEngine & crc);

}
