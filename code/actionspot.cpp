/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "actionspot.h"

#include "_map.h"
#include "_tactica.h"
#include "observerzoom.h"
#include "cell.h"
#include "gpumesh.h"
#include "gputerrain.h"
#include "lowbridge3d.h"
#include "mouse.h"
#include "renderinterp.h"
#include "tactical.h"
#include "techno.h"

#include <cmath>
#include <cstring>
#include <unordered_map>


namespace {

struct ShownModel
{
	ObjectClass const * Object = nullptr;	// Compared against to catch a recycled ID; never dereferenced.
	unsigned Picture = 0;
	float X = 0.0f;							// Of its draw point on the whole map, pixels.
	float Y = 0.0f;
	char Name[sizeof(GpuMeshInstance::Name)] = {};
};

std::unordered_map<int, ShownModel> _Shown;
unsigned _Swept = 0;


bool Is_Zoomed(void)
{
	return(Camera_Buffer_Zoom() > 1.001f);
}


// Off the zoom everything stands on whole pixels, and so do the ends of the lines.
ActionSpot In_Window(float x, float y)
{
	x -= float(TacticalMap->TacPixelX);
	y -= float(TacticalMap->TacPixelY);
	return(Is_Zoomed() ? ActionSpot{ x, y } : ActionSpot{ std::floor(x) + 0.5f, std::floor(y) + 0.5f });
}


ActionSpot Project(Coord const & at, float rise)
{
	Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(at);
	float rest_x = 0.0f;
	float rest_y = 0.0f;
	RenderInterp::Draw_Rest(at, 0.0f, rest_x, rest_y);
	return(In_Window(float(pixel.X) + rest_x, float(pixel.Y) + rest_y - (Is_Zoomed() ? rise : std::round(rise))));
}

}


ActionSpot Action_Spot(Coord const & at)
{
	return(Project(at, 0.0f));
}


ActionSpot Action_Spot_On(AbstractClass const * object, Coord const & at)
{
	ObjectClass const * const body = (object != NULL) ? object->As_ObjectClass() : NULL;
	Coord drawn;
	if (body == NULL || !RenderInterp::Lerp(body, drawn)) {
		return(Project(at, 0.0f));
	}
	bool const on_ground = (body->RTTI == RTTI_UNIT || body->RTTI == RTTI_INFANTRY) && !body->IsOnBridge && body->Get_Height_AGL() == 0;
	return(Project(at + (drawn - body->Center_Coord()), on_ground ? Drawn_Ground_Rise(drawn) : 0.0f));
}


ActionSpot Action_Spot_Middle(AbstractClass const * object, Coord const & at)
{
	ObjectClass const * const body = (object != NULL) ? object->As_ObjectClass() : NULL;
	if (body != NULL) {
		auto const found = _Shown.find(body->ID);
		// The last picture serves what is drawn after the line that leads to it.
		if (found != _Shown.end() && found->second.Object == body && GpuMesh_Picture() - found->second.Picture <= 1u) {
			ShownModel const & model = found->second;
			float low[3];
			float high[3];
			if (GpuMesh_Bounds(model.Name, low, high)) {
				return(In_Window(model.X, model.Y - ActionLineMath::Middle_Rise(low[2], high[2])));
			}
		}
	}
	return(Action_Spot_On(object, at));
}


void Action_Spot_Note(ObjectClass const & object, GpuMeshInstance const & inst)
{
	unsigned const picture = GpuMesh_Picture();
	if (picture - _Swept >= 64u) {
		std::erase_if(_Shown, [picture](auto const & item) { return(picture - item.second.Picture > 1u); });
		_Swept = picture;
	}
	ShownModel & model = _Shown[object.ID];
	model.Object = &object;
	model.Picture = picture;
	model.X = inst.DrawX + float(TacticalMap->TacPixelX);
	model.Y = inst.DrawY + float(TacticalMap->TacPixelY);
	std::memcpy(model.Name, inst.Name, sizeof(model.Name));
}


void Action_Spot_Clear(void)
{
	_Shown.clear();
	_Swept = 0;
}


float Drawn_Ground_Rise(Coord const & at)
{
	float rise = GpuTerrain_Soft_Delta_Levels(at.X, at.Y) * static_cast<float>(LEVEL_PIXEL_H_1);
	if (Map.In_Radar(at.As_Cell())) {
		rise += static_cast<float>(TacticalMap->Z_Lepton_To_Pixel(LowBridge3D::Lift_Leptons(Map[at], at.X & 0xFF, at.Y & 0xFF)));
	}
	return(rise);
}
