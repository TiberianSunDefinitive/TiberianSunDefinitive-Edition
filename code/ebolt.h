#pragma once

#include "coord.h"
#include "eboltstyle.h"

#include <cstdint>

class WeaponTypeClass;
template<class T> class DynamicVectorClass;

// Transient presentation-only electric bolt effect; never serialized or checksummed.
class EBoltDrawClass
{
	public:
		EBoltDrawClass(Coord start, Coord end, int zadjust, EBoltStyle::BoltParams const & params, std::uint32_t seed);
		~EBoltDrawClass(void);

		static EBoltDrawClass * Create(Coord start, Coord end, int zadjust, WeaponTypeClass const & weapon);
		static void Update_All(void);
		static void All_Clear(void);
		static void Draw_All(void);

		void AI(void);
		void Draw_It(void) const;

		Coord Start;
		Coord End;
		int ZAdjust = 0;
		EBoltStyle::BoltParams Params;
		int Age = 0;
		int Lifetime = EBoltStyle::DEFAULT_LIFETIME;
		std::uint32_t Seed = 0;

		static DynamicVectorClass<EBoltDrawClass *> ActiveBolts;
};
