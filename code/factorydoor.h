/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// BarGate depth mode and factory jumpjet roof-door art selection (#373, #374).

#pragma once

namespace FactoryDoor {

inline bool Gate_Is_Upright(bool is_bar_gate, int shapenum, int gate_stages)
{
	return(is_bar_gate || shapenum < gate_stages / 2);
}

template<typename ShapeT>
struct UnloadArtSelection {
	ShapeT const * BodyOverride = nullptr;
	ShapeT const * UnderDoor = nullptr;
	bool ResetZAdjust = false;
};

template<typename ShapeT>
inline UnloadArtSelection<ShapeT> Select_Unload_Art(
	bool is_unloading,
	bool exiting_is_jumpjet,
	ShapeT const * deploying_anim,
	ShapeT const * under_door_anim,
	ShapeT const * roof_deploying_anim,
	ShapeT const * under_roof_door_anim)
{
	if (!is_unloading) {
		return{};
	}
	if (exiting_is_jumpjet && (roof_deploying_anim != nullptr || under_roof_door_anim != nullptr)) {
		return{roof_deploying_anim, under_roof_door_anim, roof_deploying_anim != nullptr};
	}
	return{deploying_anim, under_door_anim, deploying_anim != nullptr};
}

}
