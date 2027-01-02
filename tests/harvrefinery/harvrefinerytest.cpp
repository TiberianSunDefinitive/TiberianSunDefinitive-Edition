#include "harvrefinery.h"
#include "foundrylogic.h"
#include "barracksflaglogic.h"
#include "airharv.h"
#include "tibstorage.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Production_Faction()
{
	using namespace ProductionFaction;
	int const both = GDI | NOD;
	CHECK(Shared(both));
	CHECK(!Shared(GDI) && !Shared(NOD));
	for (HousesType owner : {HOUSE_GOOD, HOUSE_BAD}) {
		HousesType const other = owner == HOUSE_GOOD ? HOUSE_BAD : HOUSE_GOOD;
		int const exclusive = other == HOUSE_GOOD ? GDI : NOD;

		// A captured barracks or war factory retains its roster even when built by the other side.
		CHECK(Producer(exclusive, owner) == other);
		CHECK(Product(both, Producer(exclusive, owner), owner) == other);
		CHECK(Product(exclusive, owner, other) == other);

		// A captured yard builds a refinery whose free harvester belongs to the same faction.
		HousesType const yard = Producer(both, other);
		HousesType const refinery = Product(both, yard, owner);
		HousesType const harvester = Product(both, Producer(both, refinery), owner);
		CHECK(yard == other && refinery == other && harvester == other);
		CHECK(Nod_Look(harvester, owner == HOUSE_BAD) == (other == HOUSE_BAD));

		CHECK(Priority(other, owner, false, false) > -1);
		CHECK(Priority(owner, owner, false, false) > Priority(other, owner, false, false));
		CHECK(Priority(other, owner, true, false) > Priority(owner, owner, false, false));
		CHECK(Priority(other, owner, false, true) > Priority(owner, owner, true, false));
		CHECK(Product(both, HOUSE_NONE, owner) == owner);
		CHECK(Nod_Look(HOUSE_NONE, owner == HOUSE_BAD) == (owner == HOUSE_BAD));
	}
	CHECK(Producer(1 << HOUSE_NEUTRAL, HOUSE_BAD) == HOUSE_NONE);
	CHECK(Product(both, HOUSE_MUTANT, HOUSE_GOOD) == HOUSE_GOOD);

	// A Nod owner raises its flag over GAPILE while the recruits still use GDI art.
	CHECK(BarracksFlagLogic::Use_Nod_Flag(false, false, true));
	CHECK(!Nod_Look(Product(both, Producer(GDI, HOUSE_BAD), HOUSE_BAD), true));

	// Exclusive-owner types keep their own cameo faction across cross-faction capture in Definitive mode:
	// MOBWARG / DGWEAP / GADEPT / GDISILO (Owner=GDI) stay GDI; MOBWARN / DNWEAP / Nod-only GASILO (Owner=Nod) stay Nod.
	for (bool owner_nod : {false, true}) {
		for (HousesType active : {HOUSE_NONE, HOUSE_GOOD, HOUSE_BAD}) {
			CHECK(!Nod_Cameo_Decision(GDI, true, active, owner_nod));
			CHECK(Nod_Cameo_Decision(NOD, true, active, owner_nod));
			// Shared types (e.g. shared GASILO, PROC, E1) follow the active producer/object look, falling back to owner.
			bool const expected_shared = active == HOUSE_BAD || (active == HOUSE_NONE && owner_nod);
			CHECK(Nod_Cameo_Decision(both, true, active, owner_nod) == expected_shared);
		}
		// Classic mode preserves owner-based cameo fallback when no explicit object look overrides it.
		CHECK(Nod_Cameo_Decision(GDI, false, HOUSE_NONE, owner_nod) == owner_nod);
		CHECK(Nod_Cameo_Decision(NOD, false, HOUSE_NONE, owner_nod) == owner_nod);
		// Neutral/Mutant-only types fall back to owner when Producer returns HOUSE_NONE.
		CHECK(Nod_Cameo_Decision(1 << HOUSE_NEUTRAL, true, HOUSE_NONE, owner_nod) == owner_nod);
	}

	// Primary factory suppression applies only to per-factory queue kinds (Infantry/Unit),
	// never to Construction Yards (RTTI_BUILDINGTYPE) or Helipads (RTTI_AIRCRAFTTYPE).
	CHECK(!Uses_Per_Factory_Queue(true, RTTI_BUILDINGTYPE));
	CHECK(!Uses_Per_Factory_Queue(true, RTTI_AIRCRAFTTYPE));
	CHECK(Uses_Per_Factory_Queue(true, RTTI_INFANTRYTYPE));
	CHECK(Uses_Per_Factory_Queue(true, RTTI_UNITTYPE));
	CHECK(!Uses_Per_Factory_Queue(true, RTTI_NONE));
	CHECK(!Uses_Per_Factory_Queue(false, RTTI_INFANTRYTYPE));
	CHECK(!Uses_Per_Factory_Queue(false, RTTI_UNITTYPE));
	CHECK(!Uses_Per_Factory_Queue(false, RTTI_BUILDINGTYPE));

	// Neutral/Special/Mutant houses with campaign ActsLike=0 stay non-combat; Side=GDI + ActsLike=1 resolves Nod.
	CHECK(House_Origin(HOUSE_NEUTRAL, SIDE_CIVILIAN, true, HOUSE_GOOD) == HOUSE_NEUTRAL);
	CHECK(House_Origin(HOUSE_MUTANT, SIDE_MUTANT, true, HOUSE_GOOD) == HOUSE_MUTANT);
	CHECK(House_Origin(HousesType(5), SIDE_CIVILIAN, false, HOUSE_GOOD) == HOUSE_NEUTRAL);
	CHECK(House_Origin(HousesType(4), SIDE_GDI, false, HOUSE_GOOD) == HOUSE_GOOD);	// NOD6A [Mutants] (Side=GDI, ActsLike=0)
	CHECK(House_Origin(HousesType(4), SIDE_GDI, false, HOUSE_BAD) == HOUSE_BAD);	// Campaign Nod house with Side=GDI, ActsLike=1
	CHECK(House_Origin(HousesType(4), SIDE_NOD, false, HousesType(4)) == HOUSE_BAD);

	// Origin preservation across Neutral/Mutant capture and neutralization:
	// Neutral PROC captured by Nod stays Neutral (never morphs into GDI Foundry);
	// GDI Foundry neutralized or captured by Mutants stays GDI (never morphs into NAREFN).
	CHECK(Object_Origin(HOUSE_NEUTRAL, true, HOUSE_BAD) == HOUSE_NEUTRAL);
	CHECK(Object_Origin(HOUSE_MUTANT, true, HOUSE_BAD) == HOUSE_MUTANT);
	CHECK(Object_Origin(HOUSE_GOOD, true, HOUSE_NEUTRAL) == HOUSE_GOOD);
	CHECK(Object_Origin(HOUSE_GOOD, true, HOUSE_MUTANT) == HOUSE_GOOD);
	CHECK(Object_Origin(HOUSE_BAD, true, HOUSE_NEUTRAL) == HOUSE_BAD);
	// Uncaptured Neutral/Mutant buildings from legacy saves with ActsLike=0 still resolve non-combat.
	CHECK(Object_Origin(HOUSE_GOOD, false, HOUSE_NEUTRAL) == HOUSE_NEUTRAL);
	CHECK(Object_Origin(HOUSE_GOOD, false, HOUSE_MUTANT) == HOUSE_MUTANT);
}

}

int main(void)
{
	using namespace HarvRefinery;

	// Fallback scoring without refinery preserves raw value.
	CHECK(Score_Candidate(0, false, 50) == 0);
	CHECK(Score_Candidate(12, false, 50) == 12);
	CHECK(Score_Candidate(25, false, -10) == 25);

	// Vinifera score formula: value * 100 - max(0, dist).
	CHECK(Score_Candidate(5, true, 0) == 500);
	CHECK(Score_Candidate(5, true, -7) == 500);
	CHECK(Score_Candidate(5, true, 12) == 488);
	CHECK(Score_Candidate(0, true, 50) == -50);

	// Equal richness: closer refinery wins.
	CHECK(Score_Candidate(10, true, 3) > Score_Candidate(10, true, 10));

	// Higher value beats closer lower-value cell unless distance delta exceeds 100.
	CHECK(Score_Candidate(11, true, 20) > Score_Candidate(10, true, 1));
	CHECK(Score_Candidate(10, true, 1) > Score_Candidate(11, true, 150));

	// Strict '>' tie-breaking with explicit has_best (supports negative scores).
	CHECK(Is_Better_Candidate(-50, 0, false));
	CHECK(!Is_Better_Candidate(-50, -50, true));
	CHECK(Is_Better_Candidate(-49, -50, true));
	CHECK(!Is_Better_Candidate(-51, -50, true));
	CHECK(!Is_Better_Candidate(500, 500, true));

	// Exhaustive 2^4 truth table for Can_Use_Refinery.
	for (int mask = 0; mask < 16; ++mask) {
		bool const enabled = (mask & 1) != 0;
		bool const has_ref = (mask & 2) != 0;
		bool const active = (mask & 4) != 0;
		bool const limbo = (mask & 8) != 0;
		bool const expected = enabled && has_ref && active && !limbo;
		CHECK(Can_Use_Refinery(enabled, has_ref, active, limbo) == expected);
	}

	Test_Production_Faction();

	// Only an unambiguous GDI faction uses the new art on the shared building.
	for (int mask = 0; mask < 8; ++mask) {
		CHECK(FoundryLogic::Use_Foundry((mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0) == (mask == 1));
	}

	// The return stroke retraces the pickup, including each timer rollover.
	using namespace FoundryLogic;
	for (int period = 1; period <= 16; ++period) {
		CHECK(Loader_Frame(0, period, period, false) == FIRST);
		CHECK(Loader_Frame(4, period, period, true) == STORED);
		int previous = PARKED;
		for (int stage = 0; stage < 4; ++stage) {
			for (int tick = 0; tick <= period; ++tick) {
				int const inward = Loader_Frame(stage, period, period - tick, false);
				CHECK(inward >= previous && inward <= STORED);
				CHECK(inward == Loader_Frame(stage + 1, period, tick, true));
				previous = inward;
			}
			CHECK(previous == Loader_Frame(stage + 1, period, period, false));
		}
		CHECK(Loader_Frame(1, period, 0, true) == FIRST);
		CHECK(Loader_Share(0, period, period, 1.0f, false) == 0.0f && Loader_Share(4, period, period, 1.0f, true) == 1.0f);
		CHECK(Loader_Share(3, period, 0, 0.0f, false) == 1.0f && Loader_Share(1, period, 0, 0.0f, true) == 0.0f);
		float last = 0.0f;
		for (int stage = 0; stage < 4; ++stage) {
			for (int remaining = period; remaining > 0; --remaining) {
				// A tick begins where the picture left the one before.
				float const from = Loader_Share(stage, period, remaining, 1.0f, false);
				float const to = Loader_Share(stage, period, remaining, 0.0f, false);
				CHECK(from - last < 1.0e-5f && last - from < 1.0e-5f && to >= from);
				last = to;
			}
		}
	}
	CHECK(Body_Pair(true, true, false, true));
	CHECK(!Body_Pair(false, true, true, true));
	CHECK(!Body_Pair(true, true, true, false));
	CHECK(Body_Pair(false, false, true, false));
	CHECK(!Body_Pair(false, false, false, true));
	CHECK(Cab_Travel(PARKED) == 0 && Cab_Travel(FIRST) == 0);
	CHECK(Cab_Travel(5) > 0 && Cab_Travel(5) < Cab_Travel(9));
	CHECK(Cab_Travel(9) == Cab_Travel(STORED));
	CHECK(Use_Empty_Body(PARKED, false));
	for (int frame = FIRST; frame <= STORED; ++frame) {
		CHECK(!Use_Empty_Body(frame, false));
		CHECK(Use_Empty_Body(frame, true) == (frame >= 15));
	}
	CHECK(Loader_Frame(-1, 0, 0, true) == FIRST);
	CHECK(Loader_Frame(5, 0, -1, false) == STORED);

	// Captured offshore processing platforms refine directly into spendable credits with no
	// silage cap, never triggering "Silos needed" or stalling OH-07 when silos are full or absent.
	CHECK(AirHarv::Bypasses_Storage_Wait(true, true));
	CHECK(AirHarv::Refines_Directly_To_Credits(true, true, false));
	CHECK(!AirHarv::Refines_Directly_To_Credits(true, true, true));
	CHECK(TiberiumStorage::Add_Credits(0, 28, 25) == 700);
	CHECK(TiberiumStorage::Add_Credits(500, 28, 50) == 1900);
	CHECK(!TiberiumStorage::Should_Warn_Silos_Needed(true, 60, 0));
	CHECK(TiberiumStorage::Should_Warn_Silos_Needed(true, 60, 58));

	if (g_failures > 0) {
		std::fprintf(stderr, "HarvRefineryTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("HarvRefineryTest PASSED\n");
	return(0);
}
