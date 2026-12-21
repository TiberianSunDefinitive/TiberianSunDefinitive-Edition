#include "spawnmanager.h"
#include "voxelalt.h"

#include <cstdio>
#include <limits>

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

void Test_Validate_Config(void)
{
	using namespace SpawnManager;

	// Default inactive without warnings.
	ValidatedConfig const empty = Validate_Config(Config{});
	CHECK(!empty.Active);
	CHECK(!empty.WarnMissingType && !empty.WarnNonPositiveCount && !empty.WarnCountClamped && !empty.WarnBadRegen && !empty.WarnBadReload && !empty.WarnNegativeOffset);

	// Count without type warns and stays inactive.
	ValidatedConfig const missing_type = Validate_Config(Config{false, 3, 100, 100, 0});
	CHECK(!missing_type.Active);
	CHECK(missing_type.WarnMissingType);
	CHECK(!missing_type.WarnNonPositiveCount);

	ValidatedConfig const missing_type_zero = Validate_Config(Config{false, -2, 100, 100, 0});
	CHECK(!missing_type_zero.Active);
	CHECK(missing_type_zero.WarnMissingType);
	CHECK(missing_type_zero.WarnNonPositiveCount);

	// Type with non-positive count warns and stays inactive.
	ValidatedConfig const zero_count = Validate_Config(Config{true, 0, 100, 100, 0});
	CHECK(!zero_count.Active);
	CHECK(zero_count.WarnNonPositiveCount);

	// Clamping above MAX_SPAWN_COUNT, bad rates, negative offset.
	ValidatedConfig const clamped = Validate_Config(Config{true, 99, 0, -5, -10});
	CHECK(clamped.Active);
	CHECK(clamped.SpawnCount == MAX_SPAWN_COUNT);
	CHECK(clamped.WarnCountClamped);
	CHECK(clamped.RegenRate == DEFAULT_SPAWN_REGEN_RATE);
	CHECK(clamped.WarnBadRegen);
	CHECK(clamped.ReloadRate == DEFAULT_SPAWN_RELOAD_RATE);
	CHECK(clamped.WarnBadReload);
	CHECK(clamped.MaxRandomOffset == 0);
	CHECK(clamped.WarnNegativeOffset);

	// Valid config with no warnings.
	ValidatedConfig const valid = Validate_Config(Config{true, 3, 250, 120, 64});
	CHECK(valid.Active);
	CHECK(valid.SpawnCount == 3);
	CHECK(valid.RegenRate == 250);
	CHECK(valid.ReloadRate == 120);
	CHECK(valid.MaxRandomOffset == 64);
	CHECK(!valid.WarnMissingType && !valid.WarnNonPositiveCount && !valid.WarnCountClamped && !valid.WarnBadRegen && !valid.WarnBadReload && !valid.WarnNegativeOffset);
}

void Test_Lifecycle_Launch_Return_Reload_And_Regen(void)
{
	using namespace SpawnManager;

	SlotState slots[3]{};
	CHECK(Count_Docked(slots, 3) == 3);
	CHECK(Count_Ready(slots, 3) == 3);
	CHECK(Pick_Next_Launch_Slot(slots, 3) == 0);

	// Null/zero safety.
	CHECK(Count_Docked(nullptr, 3) == 0);
	CHECK(Count_Ready(slots, 0) == 0);
	CHECK(Pick_Next_Launch_Slot(nullptr, 3) == -1);

	// Launch eligibility checks.
	CHECK(Can_Launch_Now(true, true, false, false, false, true, 0));
	CHECK(!Can_Launch_Now(false, true, false, false, false, true, 0));
	CHECK(!Can_Launch_Now(true, false, false, false, false, true, 0));
	CHECK(!Can_Launch_Now(true, true, true, false, false, true, 0));
	CHECK(!Can_Launch_Now(true, true, false, true, false, true, 0));
	CHECK(!Can_Launch_Now(true, true, false, false, true, true, 0));
	CHECK(Can_Launch_Now(true, true, false, false, true, false, 0));
	CHECK(!Can_Launch_Now(true, true, false, false, false, false, 1));

	// Simulate launch of slot 0 -> Attacking -> out of ammo -> Returning -> DockNow -> Reloading -> Idle.
	slots[0].Status = NodeStatus::Attacking;
	CHECK(Count_Docked(slots, 3) == 2);
	CHECK(Count_Ready(slots, 3) == 2);
	CHECK(Pick_Next_Launch_Slot(slots, 3) == 1);

	CHECK(Tick_Slot(slots[0], 5, 2, true, false, true, true, false, false) == SlotAction::OrderReturn);
	CHECK(slots[0].Status == NodeStatus::Returning);
	CHECK(Tick_Slot(slots[0], 5, 2, true, false, true, true, false, false) == SlotAction::None);
	CHECK(Tick_Slot(slots[0], 5, 2, true, false, true, true, true, true) == SlotAction::None); // EMP delays docking while out of limbo
	CHECK(Tick_Slot(slots[0], 5, 2, true, false, true, true, true, false) == SlotAction::DockNow);
	CHECK(slots[0].Status == NodeStatus::Reloading && slots[0].Timer == 2);
	CHECK(Count_Docked(slots, 3) == 3);
	CHECK(Count_Ready(slots, 3) == 2);

	// EMP pauses reload timer.
	CHECK(Tick_Slot(slots[0], 5, 2, true, true, true, false, true, true) == SlotAction::None);
	CHECK(slots[0].Timer == 2);
	CHECK(Tick_Slot(slots[0], 5, 2, true, true, true, false, true, false) == SlotAction::None);
	CHECK(slots[0].Timer == 1);
	CHECK(Tick_Slot(slots[0], 5, 2, true, true, true, false, true, false) == SlotAction::ReloadComplete);
	CHECK(slots[0].Status == NodeStatus::Idle && slots[0].Timer == 0);

	// Stop recalls Preparing/Attacking, ignores Idle/Reloading/Dead.
	slots[1].Status = NodeStatus::Preparing;
	CHECK(Recall_On_Stop(slots[1]) && slots[1].Status == NodeStatus::Returning);
	CHECK(!Recall_On_Stop(slots[1]));
	CHECK(!Recall_On_Stop(slots[0]));

	// In-flight destruction triggers Dead -> Regen timer (paused by EMP) -> Regenerated.
	CHECK(Tick_Slot(slots[1], 3, 2, false, false, true, false, false, false) == SlotAction::MarkedDead);
	CHECK(slots[1].Status == NodeStatus::Dead && slots[1].Timer == 3);
	CHECK(Count_Docked(slots, 3) == 2);
	CHECK(Tick_Slot(slots[1], 3, 2, false, false, true, false, false, true) == SlotAction::None);
	CHECK(slots[1].Timer == 3);
	CHECK(Tick_Slot(slots[1], 3, 2, false, false, true, false, false, false) == SlotAction::None);
	CHECK(Tick_Slot(slots[1], 3, 2, false, false, true, false, false, false) == SlotAction::None);
	CHECK(Tick_Slot(slots[1], 3, 2, false, false, true, false, false, false) == SlotAction::Regenerated);
	CHECK(slots[1].Status == NodeStatus::Idle && slots[1].Timer == 0);

	// TakeOff transitions to Attacking when target present, Returning when lost.
	slots[2].Status = NodeStatus::TakeOff;
	CHECK(Tick_Slot(slots[2], 3, 2, true, false, true, false, false, false) == SlotAction::None);
	CHECK(slots[2].Status == NodeStatus::Attacking);
	CHECK(Tick_Slot(slots[2], 3, 2, true, false, false, false, false, false) == SlotAction::OrderReturn);
	CHECK(slots[2].Status == NodeStatus::Returning);

	// Mark_Destroyed clamps bad regen rate to default.
	Mark_Destroyed(slots[2], 0);
	CHECK(slots[2].Status == NodeStatus::Dead && slots[2].Timer == DEFAULT_SPAWN_REGEN_RATE);

	// Returning aircraft already in limbo docks even if owner immobilized.
	slots[2].Status = NodeStatus::Returning;
	CHECK(Tick_Slot(slots[2], 3, 0, true, true, false, false, false, true) == SlotAction::DockNow);
	CHECK(slots[2].Status == NodeStatus::Idle); // reload_rate == 0 goes straight to Idle
}

void Test_Offsets_Pips_Weapon_And_NoSpawnAlt(void)
{
	using namespace SpawnManager;

	LaunchOffset const z = Compute_Launch_Offset(0, 12345, -6789);
	CHECK(z.DX == 0 && z.DY == 0);

	int const samples[5] = {0, 1, -1, std::numeric_limits<int>::max(), std::numeric_limits<int>::min()};
	for (int rx : samples) {
		for (int ry : samples) {
			LaunchOffset const off = Compute_Launch_Offset(64, rx, ry);
			CHECK(off.DX >= -64 && off.DX <= 64);
			CHECK(off.DY >= -64 && off.DY <= 64);
		}
	}

	PipDisplay const p0 = Pip_Display(-1, 5);
	CHECK(p0.TotalPips == 0 && p0.FilledPips == 0);
	PipDisplay const p1 = Pip_Display(99, 50);
	CHECK(p1.TotalPips == MAX_SPAWN_COUNT && p1.FilledPips == MAX_SPAWN_COUNT);
	PipDisplay const p2 = Pip_Display(3, 2);
	CHECK(p2.TotalPips == 3 && p2.FilledPips == 2);
	PipDisplay const p3 = Pip_Display(3, -1);
	CHECK(p3.TotalPips == 3 && p3.FilledPips == 0);

	CHECK(!Can_Spawner_Weapon_Fire(false, true, true, false, false, true));
	CHECK(Can_Spawner_Weapon_Fire(true, false, false, true, true, false));
	CHECK(!Can_Spawner_Weapon_Fire(true, true, false, false, false, true));
	CHECK(!Can_Spawner_Weapon_Fire(true, true, true, true, true, true));
	CHECK(Can_Spawner_Weapon_Fire(true, true, true, true, false, true));
	CHECK(!Can_Spawner_Weapon_Fire(true, true, true, false, false, false));

	// Exhaustive 2x2x2 truth table for Is_Spawn_Ion_Sensitive.
	for (int sw = 0; sw <= 1; ++sw) {
		for (int pw = 0; pw <= 1; ++pw) {
			for (int loco = 0; loco <= 1; ++loco) {
				bool const expected = (sw != 0) || (pw != 0) || (loco != 0);
				CHECK(Is_Spawn_Ion_Sensitive(sw != 0, pw != 0, loco != 0) == expected);
			}
		}
	}

	CHECK(VoxelAlt::Should_Use_NoSpawn_Model(true, true, true, 0));
	CHECK(!VoxelAlt::Should_Use_NoSpawn_Model(true, true, true, 1));
	CHECK(!VoxelAlt::Should_Use_NoSpawn_Model(false, true, true, 0));
	CHECK(!VoxelAlt::Should_Use_NoSpawn_Model(true, false, true, 0));
	CHECK(!VoxelAlt::Should_Use_NoSpawn_Model(true, true, false, 0));
}

}

int main(void)
{
	Test_Validate_Config();
	Test_Lifecycle_Launch_Return_Reload_And_Regen();
	Test_Offsets_Pips_Weapon_And_NoSpawnAlt();

	if (g_failures > 0) {
		std::fprintf(stderr, "SpawnManagerTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("SpawnManagerTest PASSED\n");
	return(0);
}
