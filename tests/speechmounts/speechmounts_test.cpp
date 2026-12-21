#include "speechmounts.h"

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
	using SpeechMounts::Build_Mount_Plan;
	using SpeechMounts::Is_Valid_Side;

	// Side bounds validation
	Expect(!Is_Valid_Side(-1, 3), "negative side invalid");
	Expect(Is_Valid_Side(0, 3), "side 0 valid");
	Expect(Is_Valid_Side(2, 3), "last side valid");
	Expect(!Is_Valid_Side(3, 3), "side count invalid");
	Expect(!Is_Valid_Side(0, 0), "empty sides invalid");

	// Own numbered archive mounted (with or without generic SPEECH.MIX)
	{
		auto p1 = Build_Mount_Plan(2, false, true, false, true);
		Expect(p1.MountNumbered && p1.NumberedId == 3 && !p1.MountGeneric, "own numbered archive without generic");
		auto p2 = Build_Mount_Plan(2, false, true, true, true);
		Expect(p2.MountNumbered && p2.NumberedId == 3 && p2.MountGeneric, "own numbered archive plus generic");
	}

	// Custom side with ONLY generic SPEECH.MIX does NOT fall back to SPEECH01/02
	{
		auto p = Build_Mount_Plan(2, false, false, true, true);
		Expect(!p.MountNumbered && p.MountGeneric, "generic-only side skips numbered fallback");
	}

	// Side with neither own numbered nor generic falls back to GDI (1) or Nod (2)
	{
		auto gdi = Build_Mount_Plan(2, false, false, false, true);
		auto nod = Build_Mount_Plan(1, true, false, false, true);
		Expect(gdi.MountNumbered && gdi.NumberedId == 1 && !gdi.MountGeneric, "non-Nod fallback uses SPEECH01");
		Expect(nod.MountNumbered && nod.NumberedId == 2 && !nod.MountGeneric, "Nod fallback uses SPEECH02");
	}

	// Valid side with zero speech archives succeeds cleanly
	{
		auto p = Build_Mount_Plan(2, false, false, false, false);
		Expect(!p.MountNumbered && p.NumberedId == 0 && !p.MountGeneric, "valid side with no archives mounts nothing");
	}

	return failures == 0 ? 0 : 1;
}
