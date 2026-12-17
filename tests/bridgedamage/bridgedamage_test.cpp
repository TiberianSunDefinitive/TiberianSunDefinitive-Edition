/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Bridge damage accumulation, warhead weighting, neighbor spread, material routing, and repair reset tests.

#include "damagelook.h"
#include "bridgeimpact.h"

#include <cmath>
#include <cstdio>
#include <memory>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Near(float a, float b, float eps = 0.001f)
{
	return std::fabs(a - b) <= eps;
}

}	// namespace

int main()
{
	using namespace DamageLook;

	// 1. Material routing across high concrete bridges, train bridges, and wooden low bridges (including BRIDGB/NLOBRDG).
	Check(Classify_Bridge_Names("BRIDGE1") == BRIDGE_STYLE_HIGH && Bridge_Material(BRIDGE_STYLE_HIGH) == MATERIAL_DECK,
		"concrete high bridge routes to MATERIAL_DECK");
	Check(Classify_Bridge_Names("BRIDGB2") == BRIDGE_STYLE_HIGH && Bridge_Material(BRIDGE_STYLE_HIGH) == MATERIAL_DECK,
		"BRIDGB* compatible concrete bridge routes to MATERIAL_DECK");
	Check(Classify_Bridge_Names("RAILBRDG1", "RAILBRDG") == BRIDGE_STYLE_RAIL && Bridge_Material(BRIDGE_STYLE_RAIL) == MATERIAL_STEEL,
		"train bridge RAILBRDG* routes to MATERIAL_STEEL");
	Check(Classify_Bridge_Names("LOBRDG07") == BRIDGE_STYLE_LOW && Bridge_Material(BRIDGE_STYLE_LOW) == MATERIAL_WOOD,
		"low bridge LOBRDG* routes to MATERIAL_WOOD");
	Check(Classify_Bridge_Names("NLOBRDG16") == BRIDGE_STYLE_LOW && Bridge_Material(BRIDGE_STYLE_LOW) == MATERIAL_WOOD,
		"NLOBRDG* compatible low bridge routes to MATERIAL_WOOD");
	Check(Classify_Bridge_Names("LOBRDGE2") == BRIDGE_STYLE_LOW_END && Bridge_Material(BRIDGE_STYLE_LOW_END) == MATERIAL_WOOD,
		"low bridge shore ends route to MATERIAL_WOOD");
	Check(Material_Of(ARMOR_NONE, KIND_BRIDGE_HIGH, false) == MATERIAL_DECK
		&& Material_Of(ARMOR_NONE, KIND_BRIDGE_LOW, false) == MATERIAL_WOOD
		&& Material_Of(ARMOR_STEEL, KIND_BRIDGE_HIGH, false) == MATERIAL_STEEL,
		"Material_Of distinguishes DECK, WOOD low bridges, and STEEL bridges");

	Check(Parse_Low_Bridge_Index("LOBRDG01") == 1 && Parse_Low_Bridge_Index("NLOBRDG27") == 27 && Parse_Low_Bridge_Index("LOBRDGE1") == 0,
		"low bridge index parser handles LOBRDG/NLOBRDG and rejects shore ends");
	Check(Parse_Low_Bridge_End_Index("LOBRDGE3") == 3 && Parse_Low_Bridge_End_Index("NLOBRDGE4") == 4 &&
		Parse_Low_Bridge_Index("OLOBRDG16") == 16 && Parse_Low_Bridge_End_Index("OLOBRDGE2") == 2 &&
		Classify_Bridge_Names("OLOBRDG16") == BRIDGE_STYLE_LOW,
		"low bridge shore end parser decodes LOBRDGE/NLOBRDGE/OLOBRDGE1..4");
	Check(Is_Low_Bridge_Gap_Index(27) && Is_Low_Bridge_Gap_Index(28) && !Is_Low_Bridge_Gap_Index(7),
		"low bridge gap check identifies 27 (EW) and 28 (NS)");
	Check(Low_Bridge_Axis(3) == BRIDGE_AXIS_EW && Low_Bridge_Axis(14) == BRIDGE_AXIS_NS,
		"low bridge axis maps EW and NS segments accurately");

	// 2. Warhead-weighted stress & scorch (only IsWallDestroyer warheads damage bridges; small-arms deal 0).
	WarheadProfile sa;
	sa.ConcreteMod = 0.25f;
	sa.WoodMod = 0.60f;
	sa.SteelMod = 0.35f;
	sa.IsWallDestroyer = false;

	WarheadProfile he;
	he.ConcreteMod = 1.00f;
	he.WoodMod = 0.75f;
	he.SteelMod = 0.70f;
	he.IsWallDestroyer = true;

	WarheadProfile fire;
	fire.ConcreteMod = 0.45f;
	fire.WoodMod = 1.00f;
	fire.SteelMod = 0.65f;
	fire.IsFire = true;
	fire.IsWoodDestroyer = true;
	fire.IsWallDestroyer = true;

	WarheadProfile fire_non_wall = fire;
	fire_non_wall.IsWallDestroyer = false;

	WarheadProfile emp;
	emp.IsEMEffect = true;

	BridgeImpactWeights const w_sa = Warhead_Bridge_Weights(sa, 100, BRIDGE_STYLE_HIGH);
	BridgeImpactWeights const w_sa_low = Warhead_Bridge_Weights(sa, 100, BRIDGE_STYLE_LOW);
	BridgeImpactWeights const w_fire_nw = Warhead_Bridge_Weights(fire_non_wall, 100, BRIDGE_STYLE_LOW);
	BridgeImpactWeights const w_he_light = Warhead_Bridge_Weights(he, 40, BRIDGE_STYLE_HIGH);
	BridgeImpactWeights const w_he = Warhead_Bridge_Weights(he, 100, BRIDGE_STYLE_HIGH);
	BridgeImpactWeights const w_fire = Warhead_Bridge_Weights(fire, 100, BRIDGE_STYLE_LOW);
	BridgeImpactWeights const w_emp = Warhead_Bridge_Weights(emp, 100, BRIDGE_STYLE_HIGH);

	Check(w_sa.StressDelta == 0.0f && w_sa.ScorchDelta == 0.0f
		&& w_sa_low.StressDelta == 0.0f && w_sa_low.ScorchDelta == 0.0f
		&& w_fire_nw.StressDelta == 0.0f && w_fire_nw.ScorchDelta == 0.0f,
		"small-arms and non-IsWallDestroyer warheads deal zero visual bridge stress/scorch");
	Check(w_he.StressDelta > w_he_light.StressDelta && w_he_light.StressDelta > 0.0f
		&& w_he.ScorchDelta > w_he_light.ScorchDelta && w_he_light.ScorchDelta > 0.0f,
		"HE warhead scales visual bridge stress and scorch proportionally with damage");
	Check(w_fire.ScorchDelta > w_he.ScorchDelta * 0.8f && w_fire.StressDelta > 0.0f,
		"Wall-destroying fire/plasma warhead produces strong scorch and wood stress");
	Check(w_emp.StressDelta == 0.0f && w_emp.ScorchDelta == 0.0f,
		"EMP warhead leaves bridge stress and scorch unchanged");

	// 3. Segment accumulation, clamping, and 0.42x / 0.16x stress + 0.35x / 0.12x scorch neighbor spread.
	auto table = std::make_unique<BridgeAccumTable>();
	BridgeSegmentKey const center = Make_Bridge_Key(BRIDGE_AXIS_EW, 20, 40);
	table->Apply_Hit(center, 0.50f, 0.40f, 1.0f);

	BridgeSegmentState const * s0 = table->Find(center);
	BridgeSegmentState const * s_m1 = table->Find(Offset_Bridge_Key(center, -1));
	BridgeSegmentState const * s_p1 = table->Find(Offset_Bridge_Key(center, 1));
	BridgeSegmentState const * s_m2 = table->Find(Offset_Bridge_Key(center, -2));
	BridgeSegmentState const * s_p2 = table->Find(Offset_Bridge_Key(center, 2));
	BridgeSegmentState const * s_p3 = table->Find(Offset_Bridge_Key(center, 3));

	Check(s0 != nullptr && Near(s0->Stress, 0.50f) && Near(s0->Scorch, 0.40f),
		"direct hit accumulates exact stress and scorch on target segment");
	Check(s_m1 != nullptr && s_p1 != nullptr
		&& Near(s_m1->Stress, 0.50f * 0.42f) && Near(s_p1->Stress, 0.50f * 0.42f)
		&& Near(s_m1->Scorch, 0.40f * 0.35f) && Near(s_p1->Scorch, 0.40f * 0.35f),
		"immediate seg +- 1 neighbors receive 0.42x stress and 0.35x scorch");
	Check(s_m2 != nullptr && s_p2 != nullptr
		&& Near(s_m2->Stress, 0.50f * 0.16f) && Near(s_p2->Stress, 0.50f * 0.16f)
		&& Near(s_m2->Scorch, 0.40f * 0.12f) && Near(s_p2->Scorch, 0.40f * 0.12f),
		"secondary seg +- 2 neighbors receive 0.16x stress and 0.12x scorch");
	Check(s_p3 == nullptr, "segments at distance >= 3 receive no spread");

	for (int i = 0; i < 8; ++i) {
		table->Apply_Hit(center, 0.50f, 0.40f, 1.0f);
	}
	s0 = table->Find(center);
	Check(s0 != nullptr && Near(s0->Stress, Look::BRIDGE_STRESS_MAX) && Near(s0->Scorch, Look::BRIDGE_SCORCH_MAX),
		"heavy bombardment clamps Stress at 1.15f and Scorch at 1.0f");

	// 4. Canonical diagonal keys round-trip cleanly across NE and NW diagonals.
	bool diag_ok = true;
	for (BridgeAxis ax : { BRIDGE_AXIS_EW, BRIDGE_AXIS_NS, BRIDGE_AXIS_DIAG_NE, BRIDGE_AXIS_DIAG_NW }) {
		BridgeSegmentKey const k = Make_Bridge_Key(ax, 33, 47);
		int rx = 0, ry = 0, dx = 0, dy = 0;
		Bridge_Step(ax, dx, dy);
		diag_ok = diag_ok && Cell_From_Bridge_Key(k, rx, ry) && rx == 33 && ry == 47;
		int nx = 0, ny = 0;
		BridgeSegmentKey const k1 = Offset_Bridge_Key(k, 1);
		diag_ok = diag_ok && Cell_From_Bridge_Key(k1, nx, ny) && nx == 33 + dx && ny == 47 + dy;
		diag_ok = diag_ok && (k1 == Make_Bridge_Key(ax, 33 + dx, 47 + dy));
	}
	Check(diag_ok, "EW, NS, and diagonal canonical segment keys round-trip with +-1 steps");

	// 5. Destroyed gap-edge boost and cue encoding.
	float g_stress = 0.05f, g_scorch = 0.02f;
	Gap_Edge_Boost(g_stress, g_scorch, false);
	Check(Near(g_stress, 0.05f) && Near(g_scorch, 0.02f), "intact non-edge cells receive zero gap boost");
	Gap_Edge_Boost(g_stress, g_scorch, true);
	Check(g_stress >= 0.72f && g_stress <= Look::BRIDGE_STRESS_MAX && g_scorch >= 0.62f && g_scorch <= Look::BRIDGE_SCORCH_MAX,
		"intact cells bordering a destroyed gap receive strong fracture and char boost");

	float const cue_legacy = Pack_Bridge_Cue(false, true, 0.5f, 0.0f);
	float const cue_sag = Pack_Bridge_Cue(true, false, 0.0f, 0.60f);
	float const cue_broken_scorch = Pack_Bridge_Cue(false, true, 0.75f, 0.80f);
	Check(cue_legacy >= 2.0f && cue_legacy < 2.5f && cue_sag >= 1.0f && cue_sag < 1.5f && cue_broken_scorch > 3.0f && cue_broken_scorch < 5.0f,
		"cue packer encodes legacy embers, sag+scorch, and broken+scorch cleanly < 5.0");

	// 6. Clean CABHUT repair reset leaves repaired span & heads pristine while preserving unrelated bridges.
	BridgeSegmentKey const other_bridge = Make_Bridge_Key(BRIDGE_AXIS_NS, 80, 12);
	table->Apply_Hit(other_bridge, 0.60f, 0.50f, 1.0f);
	table->Reset_Span(center, center.SegOffset - 10, center.SegOffset + 10);
	Check(table->Find(center) == nullptr && table->Find(Offset_Bridge_Key(center, -1)) == nullptr
		&& table->Find(Offset_Bridge_Key(center, 2)) == nullptr,
		"repair reset wipes accumulated stress & scorch across repaired span and heads");
	Check(table->Find(other_bridge) != nullptr && Near(table->Find(other_bridge)->Stress, 0.60f),
		"repair reset preserves unrelated bridge spans elsewhere on the map");

	// 7. Bounded table eviction under heavy load.
	table->Clear();
	for (int x = 0; x < 2600; ++x) {
		BridgeSegmentKey const k = Make_Bridge_Key(BRIDGE_AXIS_EW, x, 10 + (x / 100) * 5);
		BridgeSegmentState & st = table->Get_Or_Create(k);
		st.Stress = 0.25f;
	}
	Check(table->Count() <= BridgeAccumTable::MAX_ENTRIES && table->Count() == BridgeAccumTable::MAX_ENTRIES,
		"bounded accumulation table caps active entries cleanly at MAX_BRIDGE_SEGMENTS");

	Check(BridgeImpact::Damage(true, 30, 100) == 30, "infantry lose their remaining health");
	Check(BridgeImpact::Damage(false, 400, 400) == 300 && BridgeImpact::Damage(false, 100, 400) == 300 &&
		BridgeImpact::Damage(false, 801, 801) == 601, "vehicle impact scales with maximum strength and rounds up");
	Check(BridgeImpact::Landing_Frame(12, true, 0) == 12 && BridgeImpact::Landing_Frame(12, true, 2) == 14 &&
		BridgeImpact::Landing_Frame(12, false, 2) == 16, "contact follows the staggered fall on the first whole frame");
	Check(BridgeImpact::Same_Blast_Group(30, 31, 32, 32) && !BridgeImpact::Same_Blast_Group(30, 31, 33, 31),
		"blast groups cover three cells along the deck");

	Check(BridgeImpact::Share_Splash(1, 256, 256, 2.0f) && BridgeImpact::Share_Splash(2, 384, 256, 4.0f) &&
		!BridgeImpact::Share_Splash(3, 256, 256, 0.0f) && !BridgeImpact::Share_Splash(1, 512, 256, 0.0f) &&
		!BridgeImpact::Share_Splash(1, 256, 256, 5.0f), "only nearby landings within four frames share a splash, up to three pieces");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
