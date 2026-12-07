/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "combatfx.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "gpusprite.h"
#include "shaderfx.h"
#include "vehicledeathmath.h"
#include "weathermath.h"

#include <cmath>
#include <cstdio>

namespace {

WeatheringState _TestWxState;

int _Failures = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++_Failures;
	}
}

void Check_Near(float a, float b, float eps, char const * msg)
{
	if (std::fabs(a - b) > eps) {
		std::fprintf(stderr, "FAIL: %s (got %.6f, expected %.6f)\n", msg, a, b);
		++_Failures;
	}
}

}	// namespace

WeatheringState GpuSprite_Get_Weathering(void)
{
	return _TestWxState;
}

void GpuSprite_Set_Weathering_State(WeatheringState const & state)
{
	_TestWxState.active = state.active;
	_TestWxState.top = state.active ? state.top : 0;
	_TestWxState.height = state.active ? state.height : 0;
	_TestWxState.charge = (state.active && state.charge > 1.0f) ? state.charge : 1.0f;
	_TestWxState.heat = state.active ? std::clamp(state.heat, 0.0f, 1.0f) : 0.0f;
	_TestWxState.flat_pad = state.active && state.flat_pad;
}

static void Test_Updated_Caps(void)
{
	Check(GPU_CFX_MAX_QUADS == 96000, "GPU_CFX_MAX_QUADS raised to 96000");
	Check(ShaderFxLook::HoverRocket::MAX_TRAILS == 384, "HoverRocket::MAX_TRAILS raised to 384");
	Check(ShaderFxLook::BallisticShell::MAX_TRAILS == 384, "BallisticShell::MAX_TRAILS raised to 384");
	Check(ShaderFxLook::BallisticShell::MAX_KNOTS >= ShaderFxLook::HoverRocket::MAX_KNOTS,
		"BallisticShell::MAX_KNOTS remains >= HoverRocket::MAX_KNOTS for MAX_POLY");
	Check(CombatFX::POOL_MAX == 5120, "CombatFX::POOL_MAX raised to 5120");
	Check(VehicleDeathMath::Look::MAX_DEATHS == 384, "VehicleDeathMath::Look::MAX_DEATHS raised to 384");
	Check(GPU_LIGHT_TILE_BATCH_MAX == 16000, "GPU_LIGHT_TILE_BATCH_MAX keeps 16-bit IB vertices <= 64000");
}

static void Test_Light_Tile_Chunking(void)
{
	Check(GpuLight_Tile_Batch_Count(0) == 0, "0 tiles yields 0 batches");
	Check(GpuLight_Tile_Batch_Count(-5) == 0, "negative tiles yields 0 batches");
	Check(GpuLight_Tile_Batch_Count(1) == 1, "1 tile yields 1 batch");
	Check(GpuLight_Tile_Batch_Count(16000) == 1, "16000 tiles fits in 1 batch");
	Check(GpuLight_Tile_Batch_Count(16001) == 2, "16001 tiles splits into 2 batches");
	Check(GpuLight_Tile_Batch_Count(32000) == 2, "32000 tiles splits into 2 batches");

	int const totals[] = { 1, 15999, 16000, 16001, 32000, 40513 };
	for (int total : totals) {
		int const batches = GpuLight_Tile_Batch_Count(total);
		int sum = 0;
		for (int b = 0; b < batches; ++b) {
			int start = -1;
			int count = -1;
			GpuLight_Tile_Batch_Bounds(total, b, GPU_LIGHT_TILE_BATCH_MAX, start, count);
			Check(start == sum, "batch start is contiguous");
			Check(count > 0 && count <= GPU_LIGHT_TILE_BATCH_MAX, "batch count bounded by 16000");
			Check(uint32_t(count) * 4u <= 64000u, "batch vertices fit in 16-bit index space");
			sum += count;
		}
		Check(sum == total, "chunked batches cover exact tile total");
	}

	int start = 99, count = 99;
	GpuLight_Tile_Batch_Bounds(100, 5, GPU_LIGHT_TILE_BATCH_MAX, start, count);
	Check(start == 0 && count == 0, "out-of-range batch returns empty range");
}

static void Test_Weathering_Packing(void)
{
	Check(WeatherMath::Pack_Tag(false, false, 0.5f) == 0.0f, "inactive weathering tag encodes 0");
	bool active = true, flat = true;
	float heat = 1.0f;
	WeatherMath::Decode_Tag(0.0f, active, flat, heat);
	Check(!active && !flat && heat == 0.0f, "zero tag decodes inactive");

	float const code_cold = WeatherMath::Pack_Tag(true, false, 0.0f);
	WeatherMath::Decode_Tag(code_cold, active, flat, heat);
	Check(active && !flat, "cold active upright flag round-trips");
	Check_Near(heat, 0.0f, 1e-4f, "cold heat == 0");

	float const code_pad = WeatherMath::Pack_Tag(true, true, 0.30f);
	WeatherMath::Decode_Tag(code_pad, active, flat, heat);
	Check(active && flat, "flat_pad flag round-trips");
	Check_Near(heat, 0.30f, 1.0f / 255.0f + 1e-5f, "warm heat round-trips cleanly");

	float const code_fire = WeatherMath::Pack_Tag(true, false, 1.5f);
	WeatherMath::Decode_Tag(code_fire, active, flat, heat);
	Check(active && !flat, "clamped hot tag keeps upright bit");
	Check_Near(heat, 1.0f, 1e-4f, "heat clamps cleanly at 1.0");

	int const dy_cases[] = { -240, -1, 0, 48, 512 };
	int const h_cases[] = { 1, 24, 96, 320, 1024 };
	for (size_t i = 0; i < sizeof(dy_cases) / sizeof(dy_cases[0]); ++i) {
		float const packed = WeatherMath::Pack_Rows(dy_cases[i], h_cases[i]);
		int dy_out = 0, h_out = 0;
		WeatherMath::Decode_Rows(packed, dy_out, h_out);
		Check(dy_out == dy_cases[i], "Pack_Rows preserves dy exactly");
		Check(h_out == h_cases[i], "Pack_Rows preserves height exactly");
	}
}

static void Test_Building_Heat(void)
{
	WeatherMath::BuildingHeatInput cold_silo;
	cold_silo.active = true;
	Check_Near(WeatherMath::Compute_Building_Heat(cold_silo), 0.0f, 1e-5f, "cold silo emits 0 heat");

	WeatherMath::BuildingHeatInput wall;
	wall.active = true;
	wall.wall = true;
	wall.is_factory = true;
	Check_Near(WeatherMath::Compute_Building_Heat(wall), 0.0f, 1e-5f, "walls emit 0 heat");

	WeatherMath::BuildingHeatInput power;
	power.active = true;
	power.power_plant = true;
	power.power_output = 100;
	float const ph = WeatherMath::Compute_Building_Heat(power);
	Check(ph >= 0.20f && ph <= 0.35f, "active power plant emits gentle warmth in 0.20..0.35");

	power.stunned = true;
	Check_Near(WeatherMath::Compute_Building_Heat(power), 0.0f, 1e-5f, "EMP-stunned power plant stops warming");
	power.stunned = false;
	power.is_on = false;
	Check_Near(WeatherMath::Compute_Building_Heat(power), 0.0f, 1e-5f, "switched-off power plant stops warming");

	WeatherMath::BuildingHeatInput factory;
	factory.active = true;
	factory.is_factory = true;
	float const fh = WeatherMath::Compute_Building_Heat(factory);
	Check(fh >= 0.20f && fh <= 0.35f, "powered active factory emits warmth in 0.20..0.35");
	factory.power_fraction = 0.75;
	Check_Near(WeatherMath::Compute_Building_Heat(factory), 0.0f, 1e-5f, "browned-out consumer loses active heat");

	WeatherMath::BuildingHeatInput radar;
	radar.active = true;
	radar.is_radar = true;
	float const rh = WeatherMath::Compute_Building_Heat(radar);
	Check(rh >= 0.20f && rh <= 0.35f, "powered radar emits gentle warmth in 0.20..0.35");

	WeatherMath::BuildingHeatInput tech;
	tech.active = true;
	tech.is_tech = true;
	float const th = WeatherMath::Compute_Building_Heat(tech);
	Check(th >= 0.20f && th <= 0.35f, "powered tech dome emits gentle warmth in 0.20..0.35");

	WeatherMath::BuildingHeatInput burning_red;
	burning_red.active = true;
	burning_red.health_ratio = 0.20;
	burning_red.condition_red = 0.25;
	float const brh = WeatherMath::Compute_Building_Heat(burning_red);
	Check(brh >= 0.65f && brh <= 1.0f, "low-HP red building produces strong heat 0.65..1.0");

	WeatherMath::BuildingHeatInput burning_fire;
	burning_fire.active = true;
	burning_fire.health_ratio = 0.75;
	burning_fire.burning_fire = true;
	burning_fire.fire_count = 3;
	float const bfh = WeatherMath::Compute_Building_Heat(burning_fire);
	Check(bfh >= 0.65f && bfh <= 1.0f, "active fire anims produce strong heat 0.65..1.0");
}

static void Test_Weathering_Scope_Transitions(void)
{
	GpuSprite_Set_Weathering_State(WeatheringState{});
	Check(!GpuSprite_Get_Weathering().active, "initial weathering scope inactive");

	WeatheringState bld;
	bld.active = true;
	bld.top = 120;
	bld.height = 96;
	bld.charge = 3.0f;
	bld.heat = 0.28f;
	bld.flat_pad = false;

	{
		WeatheringScope s_bld(bld);
		WeatheringState cur = GpuSprite_Get_Weathering();
		Check(cur.active && cur.top == 120 && cur.height == 96 && !cur.flat_pad, "outer building scope active");
		Check_Near(cur.heat, 0.28f, 1e-5f, "outer building heat active");

		{
			WeatheringState bib = cur;
			bib.flat_pad = true;
			bib.heat = 0.0f;
			WeatheringScope s_bib(bib);
			Check(GpuSprite_Get_Weathering().active && GpuSprite_Get_Weathering().flat_pad, "bib pushes flat_pad = true");
			Check_Near(GpuSprite_Get_Weathering().heat, 0.0f, 1e-5f, "bib clears gentle roof heat");
		}

		cur = GpuSprite_Get_Weathering();
		Check(cur.active && !cur.flat_pad && std::fabs(cur.heat - 0.28f) < 1e-5f, "bib exit restores building scope");

		{
			WeatheringState off;
			off.active = false;
			WeatheringScope s_indoor(off);
			Check(!GpuSprite_Get_Weathering().active, "UnderDoorAnim suspends weathering");
		}

		cur = GpuSprite_Get_Weathering();
		Check(cur.active && cur.top == 120 && !cur.flat_pad, "UnderDoorAnim exit restores building scope");

		{
			WeatheringState unused;
			unused.active = false;
			WeatheringScope s_noop(unused, false);
			Check(GpuSprite_Get_Weathering().active, "conditional scope apply=false preserves state");
		}
	}

	Check(!GpuSprite_Get_Weathering().active, "exiting outer building scope restores inactive");
}

int main(void)
{
	Test_Updated_Caps();
	Test_Light_Tile_Chunking();
	Test_Weathering_Packing();
	Test_Building_Heat();
	Test_Weathering_Scope_Transitions();
	if (_Failures != 0) {
		std::fprintf(stderr, "weathercap: %d failure(s)\n", _Failures);
		return 1;
	}
	std::printf("weathercap: all tests passed\n");
	return 0;
}
