// A request whose identity nobody announced fails the resolve instead of ending the process,
// and the tables are empty after either result. It reads no game data.

#include "swizzle.h"

#include <cstdint>
#include <cstdio>

namespace {

int First = 1;
int Second = 2;
int Failures = 0;

void Check(bool condition, char const * what)
{
	if (!condition) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}

}	// namespace


int main(void)
{
	Swizzler.Discard();

	void * one = (void *)(uintptr_t)7;
	void * two = (void *)(uintptr_t)9;
	Swizzler.Swizzle(&one);
	Swizzler.Swizzle(&two);
	Check(one == nullptr && two == nullptr, "pointers are cleared while pending");
	Swizzler.Here_I_Am(9, &Second);
	Swizzler.Here_I_Am(7, &First);
	Check(Swizzler.Resolve(), "all announced resolves");
	Check(one == &First && two == &Second, "announced addresses are written");

	void * matched = (void *)(uintptr_t)3;
	void * orphan = (void *)(uintptr_t)4;
	Swizzler.Swizzle(&matched);
	Swizzler.Swizzle(&orphan, "OwnerClass", 3, "SlotClass", __FILE__, __LINE__);
	Swizzler.Here_I_Am(3, &Second);
	Check(!Swizzler.Resolve(), "an orphan fails the resolve");
	Check(matched == &Second, "the matched pointer is still written");
	Check(orphan == nullptr, "the orphan stays null");

	Swizzler.Here_I_Am(4, &First);
	Check(Swizzler.Resolve(), "nothing of the failed load is left over");
	Check(orphan == nullptr, "a late announcement does not reach the dropped request");

	void * none = nullptr;
	Swizzler.Swizzle(&none);
	Check(Swizzler.Resolve(), "a null identity needs no announcement");

	if (Failures == 0) {
		std::printf("swizzle: all checks passed\n");
	}
	return(Failures == 0 ? 0 : 1);
}
