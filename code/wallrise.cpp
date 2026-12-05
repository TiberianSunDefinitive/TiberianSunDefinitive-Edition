/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "wallrise.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "cell.h"
#include "draw.h"
#include "globals.h"
#include "overtype.h"
#include "partsys.h"
#include "ramp.hh"
#include "renderinterp.h"
#include "rulegate.h"
#include "rules.h"
#include "shapeset.h"
#include "tactical.h"
#include "voc.h"
#include "wallrisemath.h"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>


namespace
{
	double const GRIND_GAP_SECONDS = 2.1;		// Fewest real seconds between two grind starts, for all sections together: the sound's length, so two never overlap.
	double const SLAM_GAP_SECONDS = 2.0;		// A plan that stalls and goes on does not slam at every stall.
	int const SHAKE_MARGIN = WallRiseMath::SHAKE_PX;

	struct Entry {
		Cell Where;
		int Overlay;
		double Start;
		bool HalfSent;
	};

	struct Profile {
		std::vector<short> Base;
		int Top;
	};

	std::vector<Entry> _Entries;
	std::map<std::pair<void const *, int>, Profile> _Profiles;
	std::map<void const *, int> _SetHeights;
	double _Now = 0.0;
	double _LastGrind = -1000.0;
	double _LastSlam = -1000.0;


	bool Seen(CellClass const & cellref)
	{
		return(cellref.IsMapped && !cellref.Is_Fogged());
	}


	Coord Ground_Coord(Cell const & cell)
	{
		Coord coord = cell.As_Coord();
		coord.Z = Map.Get_Height_GL(coord);
		return(coord);
	}


	unsigned Cell_Hash(Cell const & cell)
	{
		return(((unsigned)(unsigned short)cell.X * 73856093u) ^ ((unsigned)(unsigned short)cell.Y * 19349663u));
	}


	Entry * Find(Cell const & cell)
	{
		for (Entry & entry : _Entries) {
			if (entry.Where == cell) {
				return(&entry);
			}
		}
		return(nullptr);
	}


	Profile const & Frame_Profile(ShapeSet const * shape, int frame)
	{
		auto const key = std::make_pair((void const *)shape, frame);
		auto found = _Profiles.find(key);
		if (found != _Profiles.end()) {
			return(found->second);
		}
		Profile profile;
		Rect const rect = shape->Get_Rect(frame);
		int const w = std::max(0, rect.Width);
		int const h = std::max(0, rect.Height);
		profile.Base.assign((size_t)w, -1);
		profile.Top = -1;
		unsigned char const * data = (unsigned char const *)shape->Get_Data(frame);
		if (w > 0 && h > 0 && data != nullptr) {
			if (shape->Is_RLE_Compressed(frame)) {
				profile.Top = WallRiseMath::Profile_Rle(data, w, h, profile.Base.data());
			} else {
				profile.Top = WallRiseMath::Profile_Plain(data, w, h, profile.Base.data());
			}
		}
		return(_Profiles.emplace(key, std::move(profile)).first->second);
	}


	// One height for the whole set (its art frames, the first half), so the slide does not jump when a neighbour changes the frame.
	int Set_Height(ShapeSet const * shape)
	{
		auto found = _SetHeights.find(shape);
		if (found != _SetHeights.end()) {
			return(found->second);
		}
		int top = 0x7FFF;
		int bottom = -1;
		int const frames = shape->Get_Count() / 2;
		for (int frame = 0; frame < frames; frame++) {
			Profile const & profile = Frame_Profile(shape, frame);
			if (profile.Top < 0) {
				continue;
			}
			Rect const rect = shape->Get_Rect(frame);
			top = std::min(top, rect.Y + profile.Top);
			for (short base : profile.Base) {
				if (base >= 0) {
					bottom = std::max(bottom, rect.Y + base);
				}
			}
		}
		int const height = bottom >= top ? bottom - top + 1 : 0;
		_SetHeights.emplace(shape, height);
		return(height);
	}


	// The entry's overlay is still in its cell.
	bool Still_There(Entry const & entry)
	{
		return(Map.In_Radar(entry.Where) && (int)Map[entry.Where].Overlay == entry.Overlay);
	}


	float Elapsed_Ms(Entry const & entry)
	{
		return((float)((_Now - entry.Start) * 1000.0));
	}


	void Dirty(CellClass const & cellref)
	{
		if (TacticalMap == NULL) {
			return;
		}
		Rect dirty = Union(cellref.Overlay_Render_Rect(), cellref.Overlay_Shadow_Render_Rect());
		if (!dirty.Is_Valid()) {
			return;
		}
		dirty.X -= SHAKE_MARGIN;
		dirty.Width += SHAKE_MARGIN * 2;
		dirty.Y -= TacticalRect.Y;
		TacticalMap->Register_Dirty_Area(dirty);
	}
}


void WallRise::Start(Cell const & cell, bool upright)
{
	if (!RuleGate::Walls_Rise() || ScenarioInit != 0 || Frame == 0 || !Map.In_Radar(cell)) {
		return;
	}
	CellClass const & cellref = Map[cell];
	bool const seen = Seen(cellref);
	if (!upright) {
		if (seen) {
			Spawn_Dig_Effects(Ground_Coord(cell), true);
		}
		return;
	}
	if (cellref.Overlay == OVERLAY_NONE || !OverlayTypes[cellref.Overlay]->IsWall) {
		return;
	}

	double const now = RenderInterp::Game_Seconds();
	Entry * entry = Find(cell);
	if (entry == nullptr) {
		_Entries.push_back(Entry{ cell, (int)cellref.Overlay, now, false });
	} else {
		*entry = Entry{ cell, (int)cellref.Overlay, now, false };
	}
	if (_Now < now) {
		_Now = now;
	}

	if (seen) {
		Coord const coord = Ground_Coord(cell);
		Spawn_Dig_Effects(coord, false);
		// The stock gate grind, not the tunnelling drill; SPATIAL.INI [WorldSounds] keeps GATEUP1 quiet and
		// [WorldSwap] GATEUP1@WallRise may give the rise a sound of its own.
		if (now - _LastGrind >= GRIND_GAP_SECONDS || now < _LastGrind) {
			_LastGrind = now;
			Sound_Effect(Rule->GateUpSound, coord, WORLD_OTHER, "WallRise");
		}
	}
}


bool WallRise::State(Cell const & cell, int & sink, int & dx)
{
	sink = 0;
	dx = 0;
	if (_Entries.empty()) {
		return(false);
	}
	Entry const * entry = Find(cell);
	if (entry == nullptr || !Still_There(*entry)) {
		return(false);
	}
	// A remembered wall under fog draws through the same path and must not give the real one away.
	CellClass const & cellref = Map[cell];
	if (!Seen(cellref)) {
		return(false);
	}
	ShapeSet const * shape = (ShapeSet const *)OverlayTypes[entry->Overlay]->Get_Image_Data();
	if (shape == NULL) {
		return(false);
	}
	float const ms = Elapsed_Ms(*entry);
	float const progress = WallRiseMath::Progress(ms);
	sink = WallRiseMath::Sink(Set_Height(shape), progress);
	dx = WallRiseMath::Shake(ms, Cell_Hash(cell), progress, AccessOptions.ScreenShake);
	return(sink != 0 || dx != 0);
}


bool WallRise::Hides_Shadow(Cell const & cell)
{
	if (_Entries.empty()) {
		return(false);
	}
	Entry const * entry = Find(cell);
	if (entry == nullptr || !Still_There(*entry) || !Seen(Map[cell])) {
		return(false);
	}
	return(WallRiseMath::Progress(Elapsed_Ms(*entry)) < 0.5f);
}


void WallRise::Draw(CellClass const & cell, ShapeSet const * shape, int frame, ConvertClass & convert, Point2D const & point, Rect const & cliprect, int flags, int height_offset, int brightness, int sink, int dx)
{
	if (shape == NULL || LogicalSurface == NULL) {
		return;
	}
	Rect const rect = shape->Get_Rect(frame);
	if (rect.Width <= 0 || rect.Height <= 0) {
		return;
	}
	Profile const & profile = Frame_Profile(shape, frame);
	bool const rle = shape->Is_RLE_Compressed(frame);
	int const left = cliprect.X + point.X - shape->Get_Width() / 2 + rect.X;
	int const top = cliprect.Y + point.Y - shape->Get_Height() / 2 + rect.Y;
	bool const sloped = Wall_Follows_Slope(cell);

	int width = 1;
	for (int column = 0; column < rect.Width; column += width) {
		int base = -1;
		if (!WallRiseMath::Strip(profile.Base.data(), rect.Width, column, sink, base, width)) {
			continue;
		}
		// On sloped ground each column stands on the ground under the wall's run (wallslope.h).
		int const lift = sloped ? Wall_Column_Lift(cell, frame, left + column + width / 2 - (cliprect.X + point.X)) : 0;
		Rect const window = Intersect(cliprect, Rect(left + dx + column, top - lift, width, base + 1));
		if (!window.Is_Valid()) {
			continue;
		}
		int const cut = std::max(0, (top - lift + sink + rect.Height) - (window.Y + window.Height));
		Point2D const at(cliprect.X + point.X + dx - window.X, cliprect.Y + point.Y - lift + sink - window.Y);
		Draw_Shape(*LogicalSurface, convert, shape, frame, at, window, (ShapeFlags_Type)flags, 0, height_offset - lift + WallRiseMath::Depth_Offset(sink, cut, rle), ZGRAD_90DEG, brightness);
	}
}


void WallRise::Frame_Begin(void)
{
	if (_Entries.empty()) {
		return;
	}
	_Now = RenderInterp::Game_Seconds();

	bool topped_out = false;
	Coord slam_at;
	for (size_t index = 0; index < _Entries.size(); ) {
		Entry & entry = _Entries[index];
		if (!Still_There(entry)) {
			// The removal dirties the cell by itself.
			_Entries.erase(_Entries.begin() + index);
			continue;
		}
		CellClass const & cellref = Map[entry.Where];
		bool const seen = Seen(cellref);
		float const progress = WallRiseMath::Progress(Elapsed_Ms(entry));
		if (seen && !entry.HalfSent && progress >= 0.5f) {
			Spawn_Dig_Effects(Ground_Coord(entry.Where), true);
		}
		if (progress >= 0.5f) {
			entry.HalfSent = true;
		}
		// Also on the render it tops out, so the standing draw lands.
		Dirty(cellref);
		if (progress >= 1.0f) {
			if (seen) {
				topped_out = true;
				slam_at = Ground_Coord(entry.Where);
			}
			_Entries.erase(_Entries.begin() + index);
			continue;
		}
		index++;
	}

	if (_Entries.empty() && topped_out && (_Now - _LastSlam >= SLAM_GAP_SECONDS || _Now < _LastSlam)) {
		_LastSlam = _Now;
		Sound_Effect(Rule->BuildingSlam, slam_at);
	}
}


void WallRise::Clear(void)
{
	_Entries.clear();
	_Profiles.clear();
	_SetHeights.clear();
	_Now = 0.0;
	_LastGrind = -1000.0;
	_LastSlam = -1000.0;
}
