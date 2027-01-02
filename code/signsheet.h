/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "gpumesh.h"

class ShapeSet;

/*
 * The neon signs and lit boards of the buildings that stand there as models. Their loops are pictures made to be laid over the picture of
 * the building; over a model they lay on everything before the wall as well, and where a tube was dim they covered the one painted on the
 * wall with darkness. Here the loop is a texture of the model instead: its shader paints the sign on the wall it hangs on (gpumesh_sign.sh),
 * so what stands before the wall covers it, and the wall around it takes its glow. Presentation only.
 */
namespace SignSheet
{
	// The loop first .. last - 1 of a sign as a texture. False until it has been made in the background, which the question sets off, and for
	// a sign without a true-colour picture. On success all is filled in but the look (GpuMeshSign: Level to Seed).
	// When steady is true (or for Tokyo neon files), collapses the loop into a single evenly lit steady cell.
	bool Find(ShapeSet const * shape, int first, int last, int frame, int next, float mix, GpuMeshSign & sign, bool steady = false);
	// Standalone .TC32 overloads keyed directly by art filename (no paired .SHP carrier required in TcRegistry).
	bool Find_By_File(char const * art_filename, int first, int last, int frame, int next, float mix, GpuMeshSign & sign, bool steady = false);

	// Whether SignSheet intends to take this sign loop onto a sheet (so the sprite page need not pre-scale or place it).
	// Does not start a sheet build, insert into _Sheets, or touch Asked.
	bool Takes(ShapeSet const * shape, int first, int last);
	bool Takes_By_File(char const * art_filename, int first, int last);

	// True while a recent Has_Room failure is holding off new sheets (so callers pace sprite stand-ins instead of building synchronously).
	bool Room_Held(void);

	// Marks the start of a new match's preload so a theatre change can release sheets from the previous match.
	void Begin_Match_Preload(void);

	// Gives back finished sheets whose last ask was before Begin_Match_Preload (called on a theatre change before pages are planned).
	void Release_Older_Than_Match(void);

	// Match-load preload: raises worker count for loading, queues nearby signs (nearest first), and waits up to budget_ms for in-view signs.
	void Begin_Match_Load(void);
	void Preload(ShapeSet const * shape, int first, int last, float away, bool in_view);
	void Preload_By_File(char const * art_filename, int first, int last, float away, bool in_view);
	void Wait_Match_Start(int budget_ms);

	// In-play look-ahead: queues a nearby off-screen sign if it fits within Kept_Bytes, behind all in-view signs.
	void Request_Ahead(ShapeSet const * shape, int first, int last, float away);
	void Request_Ahead_By_File(char const * art_filename, int first, int last, float away);
	bool Ahead_Full(void);

	// At the start of a picture: takes in what was made and gives back what no picture has shown for long.
	void Begin_Picture(void);
	void Shutdown(void);
}
