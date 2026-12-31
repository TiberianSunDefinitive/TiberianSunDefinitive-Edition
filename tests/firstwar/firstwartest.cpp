#include "firstwar.h"
#include <cstdio>

int main()
{
	using namespace FirstWar;
	int errors = 0;
	auto check = [&](bool pass, char const * text) {
		if (!pass) {
			std::printf("FAIL %s\n", text);
			++errors;
		}
	};
	constexpr int tile = 256;
	check(Can_Supply(true, true, 0, 8, -3 * tile, 0, tile), "empty vehicle at range limit");
	check(Can_Supply(true, true, 4, 5, tile, tile, tile), "soldier in reach");
	check(!Can_Supply(true, true, 8, 8, 0, 0, tile), "full rack");
	check(!Can_Supply(true, true, 2, 8, 3 * tile, -1, tile), "outside supply circle");
	check(!Can_Supply(false, true, 0, 8, 1, 1, tile), "no enemy resupply");
	check(!Can_Supply(true, false, 0, 8, 1, 1, tile), "ineligible receiver");
	check(Masks_Contact(false, true, true, 0, 0, tile), "jammer masks its own contact");
	check(Masks_Contact(false, true, true, 0, -6 * tile, tile), "edge of coverage");
	check(!Masks_Contact(false, true, true, 6 * tile, 1, tile), "outside jamming circle");
	check(!Masks_Contact(true, true, true, 1, 1, tile), "allied radar unaffected");
	check(!Masks_Contact(false, false, true, 1, 1, tile), "third party visible");
	check(!Masks_Contact(false, true, false, 1, 1, tile), "disabled jammer");
	check(!Within(65536, -65536, 6 * tile), "distance cannot wrap on giant maps");
	return errors != 0;
}
