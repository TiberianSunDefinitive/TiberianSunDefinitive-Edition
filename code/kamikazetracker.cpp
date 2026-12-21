#include "always.h"

#include "kamikazetracker.h"

#include "abstract.h"
#include "aircraft.h"
#include "coord.h"
#include "crc.h"
#include "object.h"
#include "rocketloco.h"
#include "rocketlogic.h"
#include "savestream.h"

namespace {

using TableType = RocketLogic::KamikazeTable<AircraftClass *, AbstractClass *>;
TableType Tracker;

}

namespace KamikazeTracker {

void Add(AircraftClass * aircraft, AbstractClass * target, Coord const & initial_coord)
{
	Tracker.Add(aircraft, target, initial_coord.X, initial_coord.Y, initial_coord.Z);
}

void Remove(AircraftClass const * aircraft)
{
	if (aircraft == nullptr) {
		return;
	}
	Tracker.Remove_Missile(const_cast<AircraftClass *>(aircraft));
}

void AI(void)
{
	std::size_t i = 0;
	while (i < Tracker.Entries.size()) {
		TableType::Entry & entry = Tracker.Entries[i];
		AircraftClass * air = entry.Missile;
		if (air == NULL || !air->IsActive || air->IsInLimbo || air->Strength <= 0) {
			Tracker.Entries.erase(Tracker.Entries.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		if (entry.Target != NULL) {
			ObjectClass * obj = entry.Target->As_ObjectClass();
			if (obj != NULL && (!obj->IsActive || obj->IsInLimbo || obj->Strength <= 0)) {
				entry.Target = NULL;
			} else {
				Coord const c = entry.Target->Center_Coord();
				entry.TargetX = c.X;
				entry.TargetY = c.Y;
				entry.TargetZ = c.Z;
			}
		}
		if (RocketLocomotionClass * rloco = dynamic_cast<RocketLocomotionClass *>(air->Locomotion.GetInterfacePtr())) {
			rloco->Update_Target_Coord(Coord(entry.TargetX, entry.TargetY, entry.TargetZ));
		}
		++i;
	}
}

void Detach(AbstractClass const * target, bool all)
{
	if (target == NULL) {
		return;
	}
	if (all) {
		std::size_t i = 0;
		while (i < Tracker.Entries.size()) {
			if (static_cast<AbstractClass const *>(Tracker.Entries[i].Missile) == target) {
				Tracker.Entries.erase(Tracker.Entries.begin() + static_cast<std::ptrdiff_t>(i));
				continue;
			}
			++i;
		}
	}
	Tracker.On_Target_Detached(const_cast<AbstractClass *>(target));
}

void Clear(void)
{
	Tracker.Clear();
}

bool Is_Empty(void)
{
	return(Tracker.Empty());
}

void Serialize(SaveStreamClass & stream)
{
	int count = Tracker.Count();
	stream.Serialize(count);

	if (stream.Is_Loading()) {
		Tracker.Clear();
		if (count < 0 || count > 10000) {
			stream.Fail();
			return;
		}
		Tracker.Entries.resize(static_cast<std::size_t>(count));
	}

	for (int i = 0; i < count; ++i) {
		TableType::Entry & entry = Tracker.Entries[static_cast<std::size_t>(i)];
		stream.Serialize(entry.Missile);
		stream.Serialize(entry.Target);
		stream.Serialize(entry.TargetX);
		stream.Serialize(entry.TargetY);
		stream.Serialize(entry.TargetZ);
	}
}

void Compute_CRC(CRCEngine & crc)
{
	crc(Tracker.Count());
	for (TableType::Entry const & entry : Tracker.Entries) {
		crc(entry.Missile != NULL ? entry.Missile->Fetch_ID() : -1);
		crc(entry.Target != NULL ? entry.Target->Fetch_ID() : -1);
		crc(entry.TargetX);
		crc(entry.TargetY);
		crc(entry.TargetZ);
	}
}

}
