#include "factorydoor.h"

#include <cstdio>

namespace {

int failures = 0;

void Check(bool ok, char const * label)
{
	if (!ok) {
		std::printf("FAIL: %s\n", label);
		failures++;
	}
}

struct DummyShape { int id; };

}

int main()
{
	// #373 BarGate depth mode.
	Check(FactoryDoor::Gate_Is_Upright(false, 0, 8), "normal gate frame 0 upright");
	Check(FactoryDoor::Gate_Is_Upright(false, 3, 8), "normal gate frame 3 upright");
	Check(!FactoryDoor::Gate_Is_Upright(false, 4, 8), "normal gate frame 4 flat");
	Check(!FactoryDoor::Gate_Is_Upright(false, 7, 8), "normal gate open frame flat");
	Check(FactoryDoor::Gate_Is_Upright(true, 0, 8), "BarGate frame 0 upright");
	Check(FactoryDoor::Gate_Is_Upright(true, 4, 8), "BarGate frame 4 upright");
	Check(FactoryDoor::Gate_Is_Upright(true, 7, 8), "BarGate fully open frame upright");

	// #374 Jumpjet roof-door art selection and fallback.
	DummyShape const deploy{1}, under{2}, roof{3}, under_roof{4};

	{
		auto const s = FactoryDoor::Select_Unload_Art(false, true, &deploy, &under, &roof, &under_roof);
		Check(s.BodyOverride == nullptr && s.UnderDoor == nullptr && !s.ResetZAdjust, "not unloading selects nothing");
	}
	{
		auto const s = FactoryDoor::Select_Unload_Art(true, false, &deploy, &under, &roof, &under_roof);
		Check(s.BodyOverride == &deploy && s.UnderDoor == &under && s.ResetZAdjust, "ground vehicle uses normal door art");
	}
	{
		auto const s = FactoryDoor::Select_Unload_Art(true, true, &deploy, &under, &roof, &under_roof);
		Check(s.BodyOverride == &roof && s.UnderDoor == &under_roof && s.ResetZAdjust, "jumpjet uses both roof shapes");
	}
	{
		auto const s = FactoryDoor::Select_Unload_Art<DummyShape>(true, true, &deploy, &under, &roof, nullptr);
		Check(s.BodyOverride == &roof && s.UnderDoor == nullptr && s.ResetZAdjust, "jumpjet with only roof body uses roof body");
	}
	{
		auto const s = FactoryDoor::Select_Unload_Art<DummyShape>(true, true, &deploy, &under, nullptr, &under_roof);
		Check(s.BodyOverride == nullptr && s.UnderDoor == &under_roof && !s.ResetZAdjust, "jumpjet with only under-roof uses under-roof");
	}
	{
		auto const s = FactoryDoor::Select_Unload_Art<DummyShape>(true, true, &deploy, &under, nullptr, nullptr);
		Check(s.BodyOverride == &deploy && s.UnderDoor == &under && s.ResetZAdjust, "jumpjet with no roof art falls back to normal door art");
	}
	{
		auto const s = FactoryDoor::Select_Unload_Art<DummyShape>(true, true, nullptr, nullptr, nullptr, nullptr);
		Check(s.BodyOverride == nullptr && s.UnderDoor == nullptr && !s.ResetZAdjust, "missing all art returns nulls safely");
	}

	if (failures == 0) {
		std::printf("FactoryDoorTest: all checks passed\n");
		return 0;
	}
	std::printf("FactoryDoorTest: %d failure(s)\n", failures);
	return 1;
}
