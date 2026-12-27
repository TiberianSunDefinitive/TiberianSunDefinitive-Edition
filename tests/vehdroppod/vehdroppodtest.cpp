#include "vehdroppod.h"

#include <cstdio>

namespace {

int _Failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		_Failures++;
	}
}

#define CHECK(x) Check((x), #x, __LINE__)

} // namespace

int main()
{
	// Vehicle pods map all 4 approach directions; infantry pods keep the original 2-frame parity.
	CHECK(VehDropPod::Drawing_Frame(0, false) == 0);
	CHECK(VehDropPod::Drawing_Frame(1, false) == 1);
	CHECK(VehDropPod::Drawing_Frame(2, false) == 0);
	CHECK(VehDropPod::Drawing_Frame(3, false) == 1);
	CHECK(VehDropPod::Drawing_Frame(0, true) == 0);
	CHECK(VehDropPod::Drawing_Frame(1, true) == 1);
	CHECK(VehDropPod::Drawing_Frame(2, true) == 2);
	CHECK(VehDropPod::Drawing_Frame(3, true) == 3);
	CHECK(VehDropPod::Drawing_Frame(4, true) == 0);
	CHECK(VehDropPod::Drawing_Frame(-1, true) == 0);

	CHECK(VehDropPod::Should_Strafe_On_Descent(false));
	CHECK(!VehDropPod::Should_Strafe_On_Descent(true));

	CHECK(!VehDropPod::Has_Custom_Payload(0));
	CHECK(VehDropPod::Has_Custom_Payload(1));
	CHECK(VehDropPod::Has_Custom_Payload(3));

	CHECK(VehDropPod::Clamp_Pick_Count(-5) == 0);
	CHECK(VehDropPod::Clamp_Pick_Count(0) == 0);
	CHECK(VehDropPod::Clamp_Pick_Count(1) == 1);
	CHECK(VehDropPod::Clamp_Pick_Count(99) == VehDropPod::MAX_PICK_COUNT);

	// PickCount == 0 drops every listed payload entry in order.
	int indices[8] = {};
	int calls = 0;
	int const all_count = VehDropPod::Select_Payload_Indices(3, 0, indices, 8, [&](int) {
		calls++;
		return 0;
	});
	CHECK(all_count == 3);
	CHECK(calls == 0);
	CHECK(indices[0] == 0 && indices[1] == 1 && indices[2] == 2);

	// PickCount > 0 selects via the caller's deterministic picker and clamps out-of-range values.
	int seq[] = {2, 99, -3};
	int seq_pos = 0;
	int const picked = VehDropPod::Select_Payload_Indices(4, 3, indices, 8, [&](int n) {
		CHECK(n == 4);
		return seq[seq_pos++];
	});
	CHECK(picked == 3);
	CHECK(indices[0] == 2);
	CHECK(indices[1] == 3);
	CHECK(indices[2] == 0);

	// Single-unit random pool pick (GAPLUG4 elite vehicle capsule).
	int single[4] = {};
	int const one = VehDropPod::Select_Payload_Indices(4, 1, single, 4, [](int) { return 1; });
	CHECK(one == 1 && single[0] == 1);

	// Empty pool and capacity caps.
	CHECK(VehDropPod::Select_Payload_Indices(0, 1, single, 4, [](int) { return 0; }) == 0);
	CHECK(VehDropPod::Select_Payload_Indices(5, 0, single, 2, [](int) { return 0; }) == 2);

	VehDropPod::DropCell const used[2] = {{10, 20}, {11, 20}};
	CHECK(VehDropPod::Is_Cell_Used(10, 20, used, 2));
	CHECK(VehDropPod::Is_Cell_Used(11, 20, used, 2));
	CHECK(!VehDropPod::Is_Cell_Used(10, 21, used, 2));
	CHECK(!VehDropPod::Is_Cell_Used(10, 20, nullptr, 2));

	CHECK(!VehDropPod::Should_Apply_Strength(false, 125));
	CHECK(!VehDropPod::Should_Apply_Strength(true, 100));
	CHECK(VehDropPod::Should_Apply_Strength(true, 125));

	CHECK(VehDropPod::Needs_Support_Refund(true, 0));
	CHECK(!VehDropPod::Needs_Support_Refund(true, 1));
	CHECK(!VehDropPod::Needs_Support_Refund(false, 0));

	// Infantry descent speed stays strictly on stock ballistic formula at all altitudes.
	CHECK(VehDropPod::Descent_Speed(1500, 75, false) == 152);
	CHECK(VehDropPod::Descent_Speed(400, 75, false) == 75);
	CHECK(VehDropPod::Descent_Speed(60, 75, false) == 75);

	// Vehicular pods stay ballistic above RETRO_BURN_HEIGHT and decelerate smoothly inside it.
	CHECK(VehDropPod::Descent_Speed(1500, 75, true) == 152);
	CHECK(VehDropPod::Descent_Speed(VehDropPod::RETRO_BURN_HEIGHT + 40, 75, true) == 75);
	CHECK(VehDropPod::Descent_Speed(VehDropPod::RETRO_BURN_HEIGHT, 75, true) == 75);
	int prev_v = VehDropPod::Descent_Speed(VehDropPod::RETRO_BURN_HEIGHT, 75, true);
	for (int h = VehDropPod::RETRO_BURN_HEIGHT - 40; h >= 10; h -= 40) {
		int const v = VehDropPod::Descent_Speed(h, 75, true);
		CHECK(v <= prev_v);
		CHECK(v >= VehDropPod::RETRO_MIN_SPEED);
		prev_v = v;
	}
	CHECK(VehDropPod::Descent_Speed(1, 75, true) == VehDropPod::RETRO_MIN_SPEED);
	CHECK(VehDropPod::Descent_Speed(100, 8, true) < 58);

	// Retro-burn state, ignition edge detection, and ground-wash factors.
	CHECK(!VehDropPod::Is_Retro_Burning(VehDropPod::RETRO_BURN_HEIGHT + 1, true));
	CHECK(VehDropPod::Is_Retro_Burning(VehDropPod::RETRO_BURN_HEIGHT, true));
	CHECK(!VehDropPod::Is_Retro_Burning(200, false));
	CHECK(!VehDropPod::Is_Retro_Burning(0, true));

	CHECK(VehDropPod::Just_Ignited_Retro(VehDropPod::RETRO_BURN_HEIGHT + 20, VehDropPod::RETRO_BURN_HEIGHT - 10, true));
	CHECK(!VehDropPod::Just_Ignited_Retro(VehDropPod::RETRO_BURN_HEIGHT - 10, VehDropPod::RETRO_BURN_HEIGHT - 50, true));
	CHECK(!VehDropPod::Just_Ignited_Retro(VehDropPod::RETRO_BURN_HEIGHT + 20, VehDropPod::RETRO_BURN_HEIGHT - 10, false));

	CHECK(VehDropPod::Retro_Burn_Factor(VehDropPod::RETRO_BURN_HEIGHT + 10, true) == 0.0f);
	CHECK(VehDropPod::Retro_Burn_Factor(300, true) == 1.0f);
	CHECK(VehDropPod::Retro_Burn_Factor(300, false) == 0.0f);
	CHECK(VehDropPod::Retro_Ground_Wash(VehDropPod::RETRO_BURN_HEIGHT, true) == 0.0f);
	CHECK(VehDropPod::Retro_Ground_Wash(100, true) > VehDropPod::Retro_Ground_Wash(400, true));

	if (_Failures > 0) {
		return 1;
	}
	std::printf("PASS: vehdroppod\n");
	return 0;
}
