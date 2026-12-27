#include "flightdynamics.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace
{
	int _Failures = 0;

	void Check(bool ok, char const * msg)
	{
		if (!ok) {
			std::printf("FAIL: %s\n", msg);
			_Failures++;
		}
	}

	void Test_Trig_LUT(void)
	{
		using namespace FlightDynamics;
		int fx = 0, fy = 0;
		Heading_Unit_Q12(0, fx, fy);
		Check(fx == 0 && fy == -4096, "DIR_N maps to (0, -4096)");

		Heading_Unit_Q12(16384, fx, fy);
		Check(fx == 4096 && fy == 0, "DIR_E maps to (+4096, 0)");

		Heading_Unit_Q12(32768, fx, fy);
		Check(fx == 0 && fy == 4096, "DIR_S maps to (0, +4096)");

		Heading_Unit_Q12(49152, fx, fy);
		Check(fx == -4096 && fy == 0, "DIR_W maps to (-4096, 0)");

		bool unit_ok = true;
		for (int i = 0; i < 256; i++) {
			Heading_Unit_Q12(static_cast<uint16_t>(i << 8), fx, fy);
			int64_t const mag2 = int64_t(fx) * fx + int64_t(fy) * fy;
			int const mag = Isqrt64(mag2);
			if (mag < 4090 || mag > 4100) {
				unit_ok = false;
				break;
			}
		}
		Check(unit_ok, "all 256 LUT angles have unit Q12 magnitude within tolerance");
	}

	void Test_VTOL_Inertia_And_Load(void)
	{
		using namespace FlightDynamics;
		int vx_u = 0, vy_u = 0, rx_u = 0, ry_u = 0;
		int vx_l = 0, vy_l = 0, rx_l = 0, ry_l = 0;
		int sx = 0, sy = 0;

		// Accelerate East from rest: unloaded should out-accelerate loaded Carryall.
		Step_Horizontal(CraftKind::VTOL, false, 16384, 0, 16, 1500, false, false, 0, 0, 0, 0, vx_u, vy_u, sx, sy, rx_u, ry_u);
		Step_Horizontal(CraftKind::VTOL, true, 16384, 0, 16, 1500, false, false, 0, 0, 0, 0, vx_l, vy_l, sx, sy, rx_l, ry_l);
		Check(vx_u > 0 && vx_u < 16 * Q8, "VTOL accelerates gradually instead of snapping to target speed");
		Check(vx_l > 0 && vx_l < vx_u, "loaded VTOL accelerates slower than unloaded VTOL");

		// Reach steady East speed, then reverse West: inertia should keep +X velocity for a tick (drift).
		for (int t = 0; t < 40; t++) {
			Step_Horizontal(CraftKind::VTOL, false, 16384, 0, 16, 2000, false, false, 0, 0, 0, 0, vx_u, vy_u, sx, sy, rx_u, ry_u);
		}
		int const pre_rev = vx_u;
		Step_Horizontal(CraftKind::VTOL, false, 49152, 0, 16, 2000, false, false, 0, 0, 0, 0, vx_u, vy_u, sx, sy, rx_u, ry_u);
		Check(pre_rev > 15 * Q8 && vx_u > 0 && vx_u < pre_rev, "VTOL carries forward momentum when reversing heading");

		// Dock damping should bring aircraft to exact zero cleanly when landing close to pad.
		for (int t = 0; t < 20; t++) {
			Step_Horizontal(CraftKind::VTOL, false, 16384, 0, 0, 32, true, false, 128, 128, 64, -64, vx_u, vy_u, sx, sy, rx_u, ry_u);
		}
		Check(vx_u == 0 && vy_u == 0 && rx_u == 0 && ry_u == 0, "docking damping snaps residual drift to exact zero");
	}

	void Test_HTOL_Turn_Bleed(void)
	{
		using namespace FlightDynamics;
		int vx_straight = 0, vy_straight = 0, rx1 = 0, ry1 = 0;
		int vx_turn = 0, vy_turn = 0, rx2 = 0, ry2 = 0;
		int sx = 0, sy = 0;
		for (int t = 0; t < 25; t++) {
			Step_Horizontal(CraftKind::HTOL, false, 16384, 0, 24, 2000, false, false, 0, 0, 0, 0, vx_straight, vy_straight, sx, sy, rx1, ry1);
			Step_Horizontal(CraftKind::HTOL, false, 16384, 2048, 24, 2000, false, false, 0, 0, 0, 0, vx_turn, vy_turn, sx, sy, rx2, ry2);
		}
		Check(vx_turn < vx_straight, "HTOL bleeds speed during a sustained hard turn");
		Check(vx_turn >= (24 * Q8 * 600) / 1000, "HTOL maintains minimum airspeed floor in hard turns");
	}

	void Test_Vertical_Lookahead(void)
	{
		using namespace FlightDynamics;
		int vz = 0, rem_z = 0, new_z = 600;
		// Ridge ahead at ground_z=300: should climb even though current cell ground is 0.
		Step_Vertical(CraftKind::VTOL, false, false, false, false, 600, 0, 300, 600, vz, rem_z, new_z);
		Check(new_z > 600 && vz > 0, "look-ahead climbs ahead of rising terrain");

		// Ground drop: descends gradually without snapping below ground_z.
		vz = 0;
		rem_z = 0;
		Step_Vertical(CraftKind::VTOL, false, true, false, false, 120, 100, 100, 0, vz, rem_z, new_z);
		Check(new_z >= 100 && new_z < 120, "landing descends smoothly without penetrating ground_z");

		// Settle onto ground_z during landing.
		for (int t = 0; t < 30; t++) {
			Step_Vertical(CraftKind::VTOL, false, true, false, false, new_z, 100, 100, 0, vz, rem_z, new_z);
		}
		Check(new_z == 100 && vz == 0, "landing settles exactly onto ground_z");
	}

	void Test_Separation_And_Bands(void)
	{
		using namespace FlightDynamics;
		int ax = 0, ay = 0, bx = 0, by = 0;
		Accumulate_Separation_Q8(10, 20, 0, 0, 768, ax, ay);
		Accumulate_Separation_Q8(20, 10, 0, 0, 768, bx, by);
		Check((ax != 0 || ay != 0) && ax == -bx && ay == -by, "co-located craft push apart deterministically in opposite directions");

		int fx = 0, fy = 0;
		Accumulate_Separation_Q8(10, 20, SEPARATION_RADIUS + 1, 0, 768, fx, fy);
		Check(fx == 0 && fy == 0, "craft outside SEPARATION_RADIUS receive zero push");

		bool saw_low = false, saw_high = false;
		for (int id = 0; id < 5; id++) {
			int const off = Altitude_Band_Offset(id);
			if (off < 0) saw_low = true;
			if (off > 0) saw_high = true;
		}
		Check(saw_low && saw_high, "altitude bands distribute across negative and positive offsets");
	}

	void Test_Weather_Wind(void)
	{
		using namespace FlightDynamics;
		int wx = 0, wy = 0;
		Compute_Wind_Push_Q8(CraftKind::VTOL, 2, WIND_CALM_THRESHOLD - 1, 20, false, wx, wy);
		Check(wx == 0 && wy == 0, "calm wind produces zero push");

		Compute_Wind_Push_Q8(CraftKind::VTOL, 2, 1024, 20, false, wx, wy);
		Check(wx > 0 && wy == 0, "east storm wind pushes VTOL along +X");

		Compute_Wind_Push_Q8(CraftKind::Dropship, 2, 1024, 18, false, wx, wy);
		Check(wx == 0 && wy == 0, "Dropship is exempt from wind push");

		Compute_Wind_Push_Q8(CraftKind::HunterSeeker, 2, 1024, 25, false, wx, wy);
		Check(wx == 0 && wy == 0, "HunterSeeker is exempt from wind push");
	}

	void Test_Ballistic_Crash(void)
	{
		using namespace FlightDynamics;
		int vx = 16 * Q8, vy = 0, vz = 0, rx = 0, ry = 0, rz = 0;
		int total_dx = 0, total_dy = 0, total_dz = 0;
		int prev_dz = 1;
		bool monotonic_z = true;
		for (int t = 0; t < 20; t++) {
			int dx = 0, dy = 0, dz = 0;
			Step_Crash(1, false, vx, vy, vz, rx, ry, rz, dx, dy, dz);
			total_dx += dx;
			total_dy += dy;
			total_dz += dz;
			if (dz > prev_dz || dz > 0) {
				monotonic_z = false;
			}
			prev_dz = dz;
		}
		Check(total_dx > 100, "crashing aircraft carries significant forward horizontal momentum");
		Check(total_dy != 0, "crashing aircraft curves laterally in bank spiral");
		Check(total_dz < -100 && monotonic_z, "crashing aircraft accelerates downward monotonically");

		// Unpowered EMP/ion fall must descend substantially faster than a damaged wreck glide.
		int uvx = 16 * Q8, uvy = 0, uvz = 0, urx = 0, ury = 0, urz = 0;
		int unpowered_dz = 0;
		for (int t = 0; t < 20; t++) {
			int dx = 0, dy = 0, dz = 0;
			Step_Crash(1, true, uvx, uvy, uvz, urx, ury, urz, dx, dy, dz);
			unpowered_dz += dz;
		}
		Check(unpowered_dz < total_dz - 200, "unpowered EMP/ion fall drops much faster than destroyed glide");
	}

	void Test_Landing_Softness_And_Jumpjet_Convergence(void)
	{
		using namespace FlightDynamics;
		// Dropship landing from 1600 AGL should decelerate smoothly so touchdown step <= 12 lep/tick.
		int cur_z = 1600;
		int vz = -30 * Q8;
		int rem_z = 0;
		int last_drop = 0;
		for (int t = 0; t < 160 && cur_z > 0; t++) {
			int new_z = cur_z;
			Step_Vertical(CraftKind::Dropship, false, true, false, false, cur_z, 0, 0, 0, vz, rem_z, new_z);
			last_drop = cur_z - new_z;
			cur_z = new_z;
		}
		Check(cur_z == 0 && last_drop <= 12, "dropship touches down softly (<= 12 lep/tick)");

		// Loaded Carryall crossing a 416-lepton bridge/cliff drop stays close to cruise level.
		cur_z = 600 + 416;
		vz = 0;
		rem_z = 0;
		int min_agl = 600;
		for (int t = 0; t < 120; t++) {
			int new_z = cur_z;
			Step_Vertical(CraftKind::VTOL, true, false, false, false, cur_z, 0, 0, 600, vz, rem_z, new_z);
			cur_z = new_z;
			if (cur_z < min_agl) min_agl = cur_z;
		}
		Check(min_agl >= 500, "loaded Carryall does not over-dip far below cruise level after a drop");

		// Fast Jumpjet (speed 24) approaching within 1 cell with landing damping converges cleanly (< 20 lep).
		int x = -220, y = 0;
		int vx = 24 * Q8, vy = 0, rx = 0, ry = 0;
		bool converged = false;
		for (int t = 0; t < 80; t++) {
			int const dist = Isqrt64(int64_t(x) * x + int64_t(y) * y);
			if (dist < 20) {
				converged = true;
				break;
			}
			uint16_t const f16 = (x <= 0) ? 16384 : 49152;
			int const target_spd = (dist < 256) ? 7 : 12;
			int sx = 0, sy = 0;
			Step_Horizontal(CraftKind::Jumpjet, false, f16, 0, target_spd, dist, dist < 256, false, 0, 0, 0, 0, vx, vy, sx, sy, rx, ry);
			x += sx;
			y += sy;
		}
		Check(converged, "fast jumpjet converges inside 20 leptons with landing damping");

		// Bridge floor invariant: taking off or landing on a deck never drops below deck_z (416).
		int bridge_z = 416;
		int bvz = 0, brem = 0;
		int out_z = bridge_z;
		Step_Vertical(CraftKind::VTOL, false, false, true, false, bridge_z, 416, 416, 600, bvz, brem, out_z);
		Check(out_z >= 416, "takeoff from bridge deck never drops below deck height");
	}

	void Test_Attitude_Signs(void)
	{
		using namespace FlightDynamics;
		AttitudeInput in{};
		in.Kind = CraftKind::VTOL;
		in.MaxSpeedLep = 20.0;
		in.TypePitchRad = 0.14f;
		in.FwdSpeedLep = 10.0;
		in.FwdAccelLep = 2.0;
		AttitudeResult const accel_pose = Compute_Target_Attitude(in);

		in.FwdAccelLep = -6.0;
		in.FwdSpeedLep = 4.0;
		AttitudeResult const brake_pose = Compute_Target_Attitude(in);
		Check(accel_pose.PitchRad > 0.0f, "accelerating VTOL pitches nose down (+PitchRad)");
		Check(brake_pose.PitchRad < 0.0f, "hard-braking VTOL flares nose up (-PitchRad)");

		in.FwdSpeedLep = 16.0;
		in.FwdAccelLep = 0.0;
		in.YawDelta16 = 512.0;
		AttitudeResult const cw_pose = Compute_Target_Attitude(in);
		in.YawDelta16 = -512.0;
		AttitudeResult const ccw_pose = Compute_Target_Attitude(in);
		Check(cw_pose.RollRad > 0.0f && ccw_pose.RollRad < 0.0f, "VTOL banks right on CW turn and left on CCW turn");

		in.Kind = CraftKind::HTOL;
		in.YawDelta16 = 0.0;
		in.VertSpeedLep = 6.0;
		AttitudeResult const climb_pose = Compute_Target_Attitude(in);
		in.VertSpeedLep = -6.0;
		AttitudeResult const dive_pose = Compute_Target_Attitude(in);
		Check(climb_pose.PitchRad < 0.0f && dive_pose.PitchRad > 0.0f, "HTOL pitches nose up climbing and nose down diving");
	}

	void Test_Determinism(void)
	{
		using namespace FlightDynamics;
		auto run_once = [](int & ox, int & oy, int & oz) {
			int vx = 0, vy = 0, vz = 0, rx = 0, ry = 0, rz = 0;
			int x = 0, y = 0, z = 0;
			for (int t = 0; t < 40; t++) {
				int dx = 0, dy = 0, dz = 0;
				int wx = 0, wy = 0;
				Compute_Wind_Push_Q8(CraftKind::VTOL, (t / 10) & 7, 700, 20, false, wx, wy);
				Step_Horizontal(CraftKind::VTOL, false, static_cast<uint16_t>(t * 1024), 1024, 18, 1000, false, false, 64, -32, wx, wy, vx, vy, dx, dy, rx, ry);
				Step_Vertical(CraftKind::VTOL, false, false, false, false, z, 0, (t % 12) * 16, 600, vz, rz, z);
				x += dx;
				y += dy;
			}
			ox = x;
			oy = y;
			oz = z;
		};
		int x1 = 0, y1 = 0, z1 = 0, x2 = 0, y2 = 0, z2 = 0;
		run_once(x1, y1, z1);
		run_once(x2, y2, z2);
		Check(x1 == x2 && y1 == y2 && z1 == z2, "identical inputs produce bit-identical integer trajectories");
	}
}

int main(void)
{
	Test_Trig_LUT();
	Test_VTOL_Inertia_And_Load();
	Test_HTOL_Turn_Bleed();
	Test_Vertical_Lookahead();
	Test_Separation_And_Bands();
	Test_Weather_Wind();
	Test_Ballistic_Crash();
	Test_Landing_Softness_And_Jumpjet_Convergence();
	Test_Attitude_Signs();
	Test_Determinism();
	return(_Failures == 0 ? 0 : 1);
}
