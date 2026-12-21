#include "locomotoraliases.h"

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
	using LocomotorAliases::LocomotorKind;
	using LocomotorAliases::Resolve_Alias;

	// Null, empty, whitespace
	Expect(Resolve_Alias(nullptr) == LocomotorKind::None, "null returns None");
	Expect(Resolve_Alias("") == LocomotorKind::None, "empty returns None");
	Expect(Resolve_Alias(" \t\r\n ") == LocomotorKind::None, "whitespace returns None");

	// All 13 locomotors and aliases across case & whitespace
	Expect(Resolve_Alias("Drive") == LocomotorKind::Drive, "Drive");
	Expect(Resolve_Alias("  drive\t") == LocomotorKind::Drive, "drive trimmed");
	Expect(Resolve_Alias("WHEELED") == LocomotorKind::Wheeled, "WHEELED");
	Expect(Resolve_Alias("Hover") == LocomotorKind::Hover, "Hover");
	Expect(Resolve_Alias("tUnNeL") == LocomotorKind::Tunnel, "tUnNeL");
	Expect(Resolve_Alias("Walk") == LocomotorKind::Walk, "Walk");
	Expect(Resolve_Alias("DropPod") == LocomotorKind::Ballistic, "DropPod -> Ballistic");
	Expect(Resolve_Alias("droppod") == LocomotorKind::Ballistic, "droppod -> Ballistic");
	Expect(Resolve_Alias("Ballistic") == LocomotorKind::Ballistic, "Ballistic");
	Expect(Resolve_Alias("Fly") == LocomotorKind::Flyer, "Fly -> Flyer");
	Expect(Resolve_Alias("FLYER") == LocomotorKind::Flyer, "FLYER -> Flyer");
	Expect(Resolve_Alias("Teleport") == LocomotorKind::Teleport, "Teleport");
	Expect(Resolve_Alias("Mech") == LocomotorKind::Mech, "Mech");
	Expect(Resolve_Alias("Jumpjet") == LocomotorKind::Jumpjet, "Jumpjet");
	Expect(Resolve_Alias("Levitate") == LocomotorKind::Levitate, "Levitate");
	Expect(Resolve_Alias("Leap") == LocomotorKind::Leap, "Leap");
	Expect(Resolve_Alias("Ship") == LocomotorKind::Ship, "Ship");
	Expect(Resolve_Alias("Rocket") == LocomotorKind::Rocket, "Rocket");
	Expect(Resolve_Alias("rocket") == LocomotorKind::Rocket, "rocket");

	// Unknown, partial, numeric, and GUID-like strings return None
	Expect(Resolve_Alias("Driv") == LocomotorKind::None, "partial rejected");
	Expect(Resolve_Alias("Drive2") == LocomotorKind::None, "suffix rejected");
	Expect(Resolve_Alias("123") == LocomotorKind::None, "numeric rejected");
	Expect(Resolve_Alias("{4A582741-9839-11d1-B709-00A024DDAFD1}") == LocomotorKind::None, "GUID not treated as alias");

	return failures == 0 ? 0 : 1;
}
