#include <cassert>
#include <cmath>
#include <cstdio>

#include "../code/vfxdemo.h"

static bool Near(float a, float b, float eps = 1e-4f) {
	return std::fabs(a - b) <= eps;
}

int main() {
	using namespace VfxDemo::RainPhysics;

	// Terminal speed monotonicity (Atlas-Ulbrich).
	float const v_drizzle = Terminal_Speed_Mps(0.5f);
	float const v_mid = Terminal_Speed_Mps(1.8f);
	float const v_heavy = Terminal_Speed_Mps(3.8f);
	assert(v_drizzle >= 1.2f && v_drizzle < v_mid && v_mid < v_heavy && v_heavy <= 9.2f);
	assert(v_drizzle < 3.0f && v_heavy > 7.5f);

	// Drag relaxation time increases with drop diameter.
	assert(Relax_Tau_Sec(0.5f) < Relax_Tau_Sec(1.8f));
	assert(Relax_Tau_Sec(1.8f) < Relax_Tau_Sec(3.8f));
	assert(Relax_Tau_Sec(0.1f) >= 0.04f && Relax_Tau_Sec(6.0f) <= 0.65f);

	// ABL logarithmic shear grows with height above ground.
	float const s0 = Log_Shear(0.0f);
	float const s1 = Log_Shear(200.0f);
	float const s2 = Log_Shear(1200.0f);
	assert(Near(s0, 0.58f, 0.01f));
	assert(s0 < s1 && s1 < s2);
	assert(Near(s2, 1.0f, 0.01f));

	// Traveling gust field: deterministic, bounded, varies in space and time.
	float sm0 = 0.0f, vr0 = 0.0f, ck0 = 0.0f;
	float sm1 = 0.0f, vr1 = 0.0f, ck1 = 0.0f;
	Gust_Field(1000.0f, 1000.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.8f, 0x12345u, sm0, vr0, ck0);
	Gust_Field(1000.0f, 1000.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.8f, 0x12345u, sm1, vr1, ck1);
	assert(Near(sm0, sm1) && Near(vr0, vr1) && Near(ck0, ck1));
	assert(sm0 >= 0.72f && sm0 <= 1.56f);
	assert(std::fabs(vr0) <= 0.33f);
	assert(ck0 >= 0.42f && ck0 <= 1.35f);
	// Advection invariance along drift coordinate.
	float sm2 = 0.0f, vr2 = 0.0f, ck2 = 0.0f;
	Gust_Field(1500.0f, 1000.0f, 500.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.8f, 0x12345u, sm2, vr2, ck2);
	assert(Near(sm0, sm2) && Near(vr0, vr2) && Near(ck0, ck2));

	// Geometric rain shadow attenuation.
	assert(Near(Rain_Shadow_Factor(0.0f, 100.0f, 1.0f), 1.0f));
	assert(Near(Rain_Shadow_Factor(200.0f, 250.0f, 1.0f), 1.0f));
	float const sh_near = Rain_Shadow_Factor(400.0f, 64.0f, 1.0f);
	float const sh_mid = Rain_Shadow_Factor(400.0f, 320.0f, 1.0f);
	assert(sh_near < 0.25f && sh_near < sh_mid && sh_mid < 1.0f);

	// Shutter-exposure motion blur + energy conservation.
	float len_slow = 0.0f, g_slow = 0.0f, len_fast = 0.0f, g_fast = 0.0f;
	Shutter_Streak(0.0f, 400.0f, SHUTTER_SEC, 6.0f, 70.0f, len_slow, g_slow);
	Shutter_Streak(600.0f, 1200.0f, SHUTTER_SEC, 6.0f, 70.0f, len_fast, g_fast);
	assert(len_slow < len_fast);
	assert(g_slow > g_fast);
	assert(len_slow >= 6.0f && len_fast <= 70.0f);

	// Blast impulse radial symmetry & decay.
	float vx = 0.0f, vy = 0.0f, vz = 0.0f, vx2 = 0.0f, vy2 = 0.0f, vz2 = 0.0f;
	Blast_Impulse_At(250.0f, 0.0f, 0.0f, 0.1f, 600.0f, 900.0f, vx, vy, vz);
	Blast_Impulse_At(-250.0f, 0.0f, 0.0f, 0.1f, 600.0f, 900.0f, vx2, vy2, vz2);
	assert(vx > 0.0f && Near(vx, -vx2, 1e-2f) && vz > 0.0f);
	float vxl = 0.0f, vyl = 0.0f, vzl = 0.0f;
	Blast_Impulse_At(250.0f, 0.0f, 0.0f, 3.0f, 600.0f, 900.0f, vxl, vyl, vzl);
	assert(std::fabs(vxl) < std::fabs(vx) * 0.05f);

	// Layout parity assertion for bgfx transient vertices.
	static_assert(sizeof(VfxDemo::RainVert) == 12 * sizeof(float), "RainVert must be 12 floats");

	std::printf("PASS: all RainPhysics tests passed\n");
	return 0;
}
