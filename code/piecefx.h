/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpieces.h"

#include <string>

/*
 * The light of the machines in meshpieces.h: the arcs of the welding arms, the ring under the machine shop's table and what the war
 * factory's gate lets out. Presentation only. Steam and flame are structfx.cpp's.
 */
namespace PieceFX
{
	// The body as it stands in this picture.
	struct View
	{
		MeshPieces::PieceType Piece = MeshPieces::PIECE_NONE;
		MeshPieces::Motion In;
		GpuMeshPose::Mat34 const * World = nullptr;
		std::string const * Names = nullptr;
		int Count = 0;
		float DrawX = 0.0f, DrawY = 0.0f;
		int ZAdjust = 0;
		float Time = 0.0f;
		unsigned Seed = 0u;
		float Night = 0.0f;
	};

	// A light at a place of a node.
	struct Light
	{
		int Node = 0;
		float At[3] = {};
		float Reach = 0.0f;
		float Colour[3] = {};
		float Strength = 0.0f;
	};

	inline constexpr int LIGHTS_MAX = 6;

	void Draw(View const & view);
	int Lights(View const & view, Light (&out)[LIGHTS_MAX]);
}
