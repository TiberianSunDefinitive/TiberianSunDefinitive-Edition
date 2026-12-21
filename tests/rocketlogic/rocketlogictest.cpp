#include "rocketlogic.h"

#include <cmath>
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

void Test_Registry_And_Sanitize(void)
{
	using namespace RocketLogic;

	RocketRegistry reg;
	CHECK(reg.Count() == 0);
	CHECK(reg.Find_Or_Add("") == -1);
	CHECK(reg.Find_For_Aircraft(nullptr) == nullptr);
	CHECK(reg.Find_For_Aircraft("") == nullptr);

	int const i0 = reg.Find_Or_Add("V3Rocket");
	int const i1 = reg.Find_Or_Add("v3rocket");
	int const i2 = reg.Find_Or_Add("CruiseRocket");
	CHECK(i0 == 0 && i1 == 0 && i2 == 1);
	CHECK(reg.Count() == 2);

	reg.Entries[0].AircraftName = "V3MSL";
	reg.Entries[0].Damage = 200;
	reg.Entries[1].AircraftName = "v3msl"; // duplicate aircraft association
	reg.Entries[1].Damage = 999;

	RocketTypeEntry const * found = reg.Find_For_Aircraft("V3msl");
	CHECK(found != nullptr && found->Damage == 200);
	CHECK(reg.Find_For_Aircraft("UNKNOWN") == nullptr);

	RocketTypeEntry bad{};
	bad.PauseFrames = -5;
	bad.TiltFrames = -10;
	bad.PitchInitial = -2.5f;
	bad.PitchFinal = 3.5f;
	bad.TurnRate = 0.0f;
	bad.RaiseRate = -3;
	bad.Acceleration = -1.0f;
	bad.Altitude = -100;
	bad.Damage = -50;
	bad.EliteDamage = -1;
	bad.BodyLength = -32;
	bad.CloseEnoughFactor = -0.5f;
	bad.TrailSpawnDelay = -4;
	bad.TrailAppearDelay = -2;
	bad.Inaccuracy = -20;
	Sanitize(bad);

	CHECK(bad.PauseFrames == 0);
	CHECK(bad.TiltFrames == 0);
	CHECK(bad.PitchInitial == -1.0f);
	CHECK(bad.PitchFinal == 1.0f);
	CHECK(bad.TurnRate >= 0.001f);
	CHECK(bad.RaiseRate == 0);
	CHECK(bad.Acceleration >= 0.01f);
	CHECK(bad.Altitude == 0);
	CHECK(bad.Damage == 0);
	CHECK(bad.EliteDamage == -1); // unset sentinel preserved
	CHECK(bad.BodyLength == 0);
	CHECK(bad.CloseEnoughFactor == 0.0f);
	CHECK(bad.TrailSpawnDelay == 0);
	CHECK(bad.TrailAppearDelay == 0);
	CHECK(bad.Inaccuracy == 0);

	reg.Reset();
	CHECK(reg.Count() == 0);
}

void Test_Payload_Scatter_Offsets_And_Launch_Gate(void)
{
	using namespace RocketLogic;

	RocketTypeEntry cfg{};
	cfg.Damage = 200;
	cfg.EliteDamage = -1;
	ResolvedPayload const p0 = Resolve_Payload(cfg, false, false);
	ResolvedPayload const p1 = Resolve_Payload(cfg, true, false);
	ResolvedPayload const p2 = Resolve_Payload(cfg, true, true);
	CHECK(p0.Damage == 200 && !p0.UseEliteWarhead);
	CHECK(p1.Damage == 200 && !p1.UseEliteWarhead);
	CHECK(p2.Damage == 200 && p2.UseEliteWarhead);

	cfg.EliteDamage = 400;
	ResolvedPayload const p3 = Resolve_Payload(cfg, false, true);
	ResolvedPayload const p4 = Resolve_Payload(cfg, true, true);
	ResolvedPayload const p5 = Resolve_Payload(cfg, true, false);
	CHECK(p3.Damage == 200 && !p3.UseEliteWarhead);
	CHECK(p4.Damage == 400 && p4.UseEliteWarhead);
	CHECK(p5.Damage == 400 && !p5.UseEliteWarhead);

	ScatterOffset const sz = Compute_Inaccuracy_Offset(0, 123, -456);
	CHECK(sz.DX == 0 && sz.DY == 0);

	int const samples[5] = {0, 1, -1, std::numeric_limits<int>::max(), std::numeric_limits<int>::min()};
	for (int rx : samples) {
		for (int ry : samples) {
			ScatterOffset const a = Compute_Inaccuracy_Offset(128, rx, ry);
			ScatterOffset const b = Compute_Inaccuracy_Offset(128, rx, ry);
			CHECK(a.DX >= -128 && a.DX <= 128);
			CHECK(a.DY >= -128 && a.DY <= 128);
			CHECK(a.DX == b.DX && a.DY == b.DY);
		}
	}

	// Alternating spawn offsets for Burst > 1.
	LaunchCoordOffset const b1 = Compute_Alternating_Spawn_Offset(1, 1, 10, 20, 30);
	CHECK(b1.DX == 0 && b1.DY == 0 && b1.DZ == 0);
	CHECK(Compute_Alternating_Spawn_Offset(0, 2, 10, 20, 30).DX == 0);
	LaunchCoordOffset const b2s1 = Compute_Alternating_Spawn_Offset(1, 2, 10, 20, 30);
	CHECK(b2s1.DX == 10 && b2s1.DY == 20 && b2s1.DZ == 30);
	CHECK(Compute_Alternating_Spawn_Offset(2, 2, 10, 20, 30).DX == 0);
	CHECK(Compute_Alternating_Spawn_Offset(1, 4, 10, 20, 30).DX == 10);
	CHECK(Compute_Alternating_Spawn_Offset(2, 4, 10, 20, 30).DX == 0);
	CHECK(Compute_Alternating_Spawn_Offset(3, 4, 10, 20, 30).DX == 10);
	CHECK(Compute_Alternating_Spawn_Offset(5, 4, 10, 20, 30).DX == 0);
	CHECK(Compute_Alternating_Spawn_Offset(-1, 4, 10, 20, 30).DX == 0);

	// Moving carrier refused only for MissileSpawn.
	CHECK(Can_Launch_Missile_Spawner(false, false));
	CHECK(Can_Launch_Missile_Spawner(false, true));
	CHECK(Can_Launch_Missile_Spawner(true, false));
	CHECK(!Can_Launch_Missile_Spawner(true, true));
}

void Test_Pitch_Matrix_And_Trail_Coord(void)
{
	using namespace RocketLogic;

	CHECK(std::fabs(Compute_Pitch_Matrix_Radians(0.0f)) < 1e-5f);
	CHECK(Compute_Pitch_Matrix_Radians(1.0f) < 0.0f);
	CHECK(Compute_Pitch_Matrix_Radians(-1.0f) > 0.0f);
	CHECK(std::fabs(Compute_Pitch_Matrix_Radians(5.0f) - (-PI_F * 0.5f)) < 1e-5f);
	CHECK(std::fabs(Compute_Pitch_Matrix_Radians(-5.0f) - (PI_F * 0.5f)) < 1e-5f);

	TrailCoord const flat = Compute_Trail_Coord(1000, 2000, 300, 1.0f, 0.0f, 0.0f, 256);
	CHECK(flat.X == 872 && flat.Y == 2000 && flat.Z == 300);

	TrailCoord const vertical = Compute_Trail_Coord(1000, 2000, 300, 1.0f, 0.0f, 1.0f, 256);
	CHECK(vertical.X == 1000 && vertical.Y == 2000 && vertical.Z == 172);
}

void Test_Lazy_Curve_Full_Lifecycle(void)
{
	using namespace RocketLogic;

	RocketTypeEntry cfg{};
	cfg.PauseFrames = 2;
	cfg.TiltFrames = 4;
	cfg.PitchInitial = 0.2f;
	cfg.PitchFinal = 0.5f;
	cfg.TurnRate = 0.05f;
	cfg.Acceleration = 2.0f;
	cfg.Altitude = 500;
	cfg.BodyLength = 256;
	cfg.LazyCurve = true;
	cfg.CruiseMissile = false;
	cfg.TrailSpawnDelay = 3;

	FlightState st{};
	Init_Flight(st, cfg, 0, 0, 0, 2500, 0, 0);
	CHECK(st.Phase == FlightPhase::Paused && st.PhaseTimer == 2);

	int takeoff_count = 0;
	int explode_count = 0;
	bool saw_tilting = false;
	bool saw_gaining = false;
	bool saw_flight = false;
	bool saw_closing = false;
	int trail_frames_seen = 0;
	int last_trail_step = -100;

	for (int step = 0; step < 600; ++step) {
		StepResult const r = Step_Flight(st, cfg, 32, 0);
		if (r.SpawnTakeoffAnim) ++takeoff_count;
		if (r.ShouldExplode) ++explode_count;
		if (st.Phase == FlightPhase::Tilting) saw_tilting = true;
		if (st.Phase == FlightPhase::GainingAltitude) saw_gaining = true;
		if (st.Phase == FlightPhase::Flight) saw_flight = true;
		if (st.Phase == FlightPhase::ClosingIn) saw_closing = true;
		if (r.SpawnTrailAnim) {
			if (trail_frames_seen > 0) {
				CHECK(step - last_trail_step == cfg.TrailSpawnDelay + 1);
			}
			last_trail_step = step;
			++trail_frames_seen;
		}
		if (st.HasExploded) {
			break;
		}
	}

	CHECK(saw_tilting && saw_gaining && saw_flight && saw_closing);
	CHECK(takeoff_count == 1);
	CHECK(explode_count == 1);
	CHECK(trail_frames_seen > 2);
	CHECK(st.Phase == FlightPhase::Exploded);

	// Subsequent steps after explosion emit nothing.
	for (int i = 0; i < 5; ++i) {
		StepResult const after = Step_Flight(st, cfg, 32, 0);
		CHECK(!after.ShouldExplode && !after.SpawnTakeoffAnim && !after.SpawnTrailAnim);
	}
}

void Test_NonLazy_And_Cruise_And_ZeroPrep(void)
{
	using namespace RocketLogic;

	// Non-lazy rocket levels out and dives by CloseEnoughFactor.
	{
		RocketTypeEntry cfg{};
		cfg.PauseFrames = 0;
		cfg.TiltFrames = 0;
		cfg.PitchInitial = 0.5f;
		cfg.PitchFinal = 0.5f;
		cfg.TurnRate = 0.1f;
		cfg.Acceleration = 4.0f;
		cfg.Altitude = 400;
		cfg.LazyCurve = false;
		cfg.CruiseMissile = false;
		cfg.CloseEnoughFactor = 1.0f;

		FlightState st{};
		Init_Flight(st, cfg, 0, 0, 0, 2400, 0, 0);
		// Immediate transition from Paused -> GainingAltitude with zero PauseFrames and zero TiltFrames.
		StepResult const first = Step_Flight(st, cfg, 32, 0);
		CHECK(first.SpawnTakeoffAnim);
		CHECK(st.Phase == FlightPhase::GainingAltitude);

		bool saw_flight = false;
		bool saw_closing = false;
		int explodes = 0;
		for (int i = 0; i < 400 && !st.HasExploded; ++i) {
			StepResult const r = Step_Flight(st, cfg, 32, 0);
			if (r.ShouldExplode) ++explodes;
			if (st.Phase == FlightPhase::Flight) saw_flight = true;
			if (st.Phase == FlightPhase::ClosingIn) saw_closing = true;
		}
		CHECK(saw_flight && saw_closing && explodes == 1 && st.HasExploded);
	}

	// CruiseMissile rises vertically during Tilting and VerticalTakeOff.
	{
		RocketTypeEntry cfg{};
		cfg.PauseFrames = 0;
		cfg.TiltFrames = 3;
		cfg.RaiseRate = 10;
		cfg.Acceleration = 4.0f;
		cfg.Altitude = 300;
		cfg.LazyCurve = false;
		cfg.CruiseMissile = true;
		cfg.CloseEnoughFactor = 1.0f;

		FlightState st{};
		Init_Flight(st, cfg, 0, 0, 0, 2000, 0, 0);
		Step_Flight(st, cfg, 32, 0); // Paused -> Tilting
		CHECK(st.Phase == FlightPhase::Tilting);
		Step_Flight(st, cfg, 32, 0); // Tilting raises Z
		CHECK(st.PosZ == 10);

		bool saw_vto = false;
		bool saw_flight = false;
		int takeoff = 0;
		int explodes = 0;
		for (int i = 0; i < 400 && !st.HasExploded; ++i) {
			StepResult const r = Step_Flight(st, cfg, 32, 0);
			if (r.SpawnTakeoffAnim) ++takeoff;
			if (r.ShouldExplode) ++explodes;
			if (st.Phase == FlightPhase::VerticalTakeOff) {
				saw_vto = true;
				CHECK(st.PosX == 0 && st.PosY == 0);
			}
			if (st.Phase == FlightPhase::Flight) saw_flight = true;
		}
		CHECK(saw_vto && saw_flight && takeoff == 1 && explodes == 1);
	}
}

void Test_Kamikaze_Table(void)
{
	using namespace RocketLogic;

	int m1 = 1, m2 = 2, t1 = 10, t2 = 20;
	KamikazeTable<int *, int *> table;
	CHECK(table.Empty() && table.Count() == 0);

	table.Add(nullptr, &t1, 1, 2, 3);
	CHECK(table.Empty());

	table.Add(&m1, &t1, 100, 200, 300);
	table.Add(&m2, &t2, 400, 500, 600);
	CHECK(table.Count() == 2);

	// Duplicate missile replaces existing entry.
	table.Add(&m1, &t1, 111, 222, 333);
	CHECK(table.Count() == 2);
	CHECK(table.Entries[0].TargetX == 111 && table.Entries[0].TargetY == 222 && table.Entries[0].TargetZ == 333);

	// Detaching target clears pointer while preserving last coordinate.
	table.On_Target_Detached(&t1);
	CHECK(table.Entries[0].Target == nullptr);
	CHECK(table.Entries[0].TargetX == 111 && table.Entries[0].TargetY == 222 && table.Entries[0].TargetZ == 333);
	CHECK(table.Entries[1].Target == &t2);

	CHECK(table.Remove_Missile(&m1));
	CHECK(!table.Remove_Missile(&m1));
	CHECK(table.Count() == 1);

	table.Clear();
	CHECK(table.Empty());
}

}

int main(void)
{
	Test_Registry_And_Sanitize();
	Test_Payload_Scatter_Offsets_And_Launch_Gate();
	Test_Pitch_Matrix_And_Trail_Coord();
	Test_Lazy_Curve_Full_Lifecycle();
	Test_NonLazy_And_Cruise_And_ZeroPrep();
	Test_Kamikaze_Table();

	if (g_failures > 0) {
		std::fprintf(stderr, "RocketLogicTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("RocketLogicTest PASSED\n");
	return(0);
}
