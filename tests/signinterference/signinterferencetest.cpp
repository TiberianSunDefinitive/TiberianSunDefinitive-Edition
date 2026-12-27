/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "signinterference.h"

#include <cmath>
#include <cstdio>

namespace
{
	int _Failures = 0;

	void Check(bool cond, char const * msg)
	{
		if (!cond) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			++_Failures;
		}
	}
}

int main()
{
	using namespace SignInterference;

	// 1. Calm clear weather with no EMP or Ion Blast -> zero disturbance.
	{
		Inputs in;
		State const st = Evaluate(in);
		Check(st.Strength == 0.0f && !st.IsEmp, "calm weather has zero interference");
	}

	// 2. Gathering Ion storm ramps smoothly above ION_LEVEL_START.
	{
		Inputs in;
		in.IonLevel = 600;
		State const st = Evaluate(in);
		Check(st.Strength > 0.45f && st.Strength < 0.70f && !st.IsEmp, "gathering ion level ramps smoothly");
	}

	// 3. Full active Ion Storm produces strong non-EMP interference.
	{
		Inputs in;
		in.IonStormActive = true;
		in.IonLevel = 1024;
		State const st = Evaluate(in);
		Check(st.Strength >= 0.85f && !st.IsEmp, "active ion storm yields strong ion disturbance");
	}

	// 4. Nearby Ion Cannon blast triggers strong surge even in clear skies.
	{
		Inputs in;
		in.IonBlastDistCells = 4.0f;
		State const st = Evaluate(in);
		Check(st.Strength > 0.80f && !st.IsEmp, "nearby ion blast triggers interference surge");
	}

	// 5. Direct EMP stun dominates with IsEmp=true and full 1.0 strength.
	{
		Inputs in;
		in.IonStormActive = true;
		in.BuildingStunFrames = 120;
		State const st = Evaluate(in);
		Check(st.Strength == 1.0f && st.IsEmp, "direct EMP stun dominates at 1.0");
	}

	// 6. Active EMP bubble catches neutral/nearby buildings within Spread + edge cells.
	{
		Inputs in;
		in.EmpDistCells = 5.0f;
		in.EmpSpreadCells = 6.0f;
		State const st = Evaluate(in);
		Check(st.Strength >= 0.90f && st.IsEmp, "EMP bubble inside radius triggers IsEmp");

		in.EmpDistCells = 7.5f;
		State const edge = Evaluate(in);
		Check(edge.Strength > 0.50f && edge.Strength < 0.95f && edge.IsEmp, "EMP bubble edge falls off smoothly");

		in.EmpDistCells = 12.0f;
		State const far_st = Evaluate(in);
		Check(far_st.Strength == 0.0f && !far_st.IsEmp, "outside EMP radius has zero disturbance");
	}

	// 7. Packing encodes strength, EMP (+2), and ReduceFlashes (+4) cleanly without colliding.
	{
		State st;
		st.Strength = 0.75f;
		st.IsEmp = true;
		float const p_norm = Pack_Param(st, false);
		float const p_red = Pack_Param(st, true);
		Check(std::fabs(p_norm - 2.75f) < 1e-4f, "pack EMP without ReduceFlashes");
		Check(std::fabs(p_red - 6.75f) < 1e-4f, "pack EMP with ReduceFlashes");
	}

	if (_Failures != 0) {
		return 1;
	}
	std::printf("SignInterferenceTest: PASS\n");
	return 0;
}
