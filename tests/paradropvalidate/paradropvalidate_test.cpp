#include "paradropvalidate.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using namespace ParadropValidate;

	// Off-map refused for every object type
	{
		PlacementResult r = Validate_Placement({ false, false, false, true, true, true });
		Expect(!r.Allowed && !r.OnBridge && !r.CenterInCell, "off-map drop refused");
	}

	// Valid vehicle drop centers in cell
	{
		PlacementResult r = Validate_Placement({ true, false, false, true, true, true });
		Expect(r.Allowed && !r.OnBridge && r.CenterInCell, "valid vehicle drop centered on ground");
	}

	// Valid infantry drop preserves spot coordinates
	{
		PlacementResult r = Validate_Placement({ true, false, false, true, true, false });
		Expect(r.Allowed && !r.OnBridge && !r.CenterInCell, "valid infantry drop uncentered");
	}

	// Impassable cell refused for foot objects
	{
		PlacementResult r = Validate_Placement({ true, false, false, true, false, true });
		Expect(!r.Allowed, "impassable cell refused for vehicle");
	}

	// Traversable bridge deck sets OnBridge
	{
		PlacementResult r = Validate_Placement({ true, true, true, true, true, true });
		Expect(r.Allowed && r.OnBridge && r.CenterInCell, "traversable bridge deck sets OnBridge and centers vehicle");
	}

	// Non-traversable under-bridge strip refused for both foot and non-foot
	{
		PlacementResult r1 = Validate_Placement({ true, true, false, true, true, false });
		PlacementResult r2 = Validate_Placement({ true, true, false, false, true, false });
		Expect(!r1.Allowed && !r2.Allowed, "non-traversable under-bridge strip refused");
	}

	// Destroyed bridge (!IsUnderBridge) falls back to normal passability
	{
		PlacementResult r = Validate_Placement({ true, false, false, true, false, false });
		Expect(!r.Allowed, "broken bridge impassable cell refused");
		PlacementResult r2 = Validate_Placement({ true, false, false, true, true, false });
		Expect(r2.Allowed && !r2.OnBridge, "broken bridge passable ground allowed without OnBridge");
	}

	// Non-foot object (e.g. bomb bullet) allowed on clear cell
	{
		PlacementResult r = Validate_Placement({ true, false, false, false, false, false });
		Expect(r.Allowed && !r.OnBridge && !r.CenterInCell, "non-foot bullet drop allowed");
	}

	// Parachute type selection
	Expect(Select_Parachute_Kind(true) == ParachuteKind::Bomb, "bullet uses BombParachute");
	Expect(Select_Parachute_Kind(false) == ParachuteKind::Standard, "non-bullet uses Parachute");

	return failures == 0 ? 0 : 1;
}
