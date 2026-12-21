#include "always.h"

#include "ebolt.h"

#include "_map.h"
#include "_rand.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "dsurface.h"
#include "globals.h"
#include "goptions.h"
#include "light.h"
#include "random.h"
#include "rgb.h"
#include "scenario.h"
#include "shaderfx.h"
#include "tactical.h"
#include "vector.h"
#include "video.h"
#include "weapon.h"

#include <algorithm>

DynamicVectorClass<EBoltDrawClass *> EBoltDrawClass::ActiveBolts;

namespace {

std::uint32_t _NextBoltSeed = 1u;

EBoltStyle::Rgb To_Rgb(RGBClass const & color)
{
	return EBoltStyle::Rgb{
		static_cast<unsigned char>(color.Get_Red()),
		static_cast<unsigned char>(color.Get_Green()),
		static_cast<unsigned char>(color.Get_Blue())
	};
}

RGBClass To_RGBClass(EBoltStyle::Rgb const & color)
{
	return RGBClass(color.R, color.G, color.B);
}

}

EBoltDrawClass::EBoltDrawClass(Coord start, Coord end, int zadjust, EBoltStyle::BoltParams const & params, std::uint32_t seed) :
	Start(start),
	End(end),
	ZAdjust(zadjust),
	Params(params),
	Age(0),
	Lifetime(EBoltStyle::Clamp_Lifetime(params.Lifetime)),
	Seed(seed != 0u ? seed : 0x9E3779B9u)
{
	Params.SegmentCount = EBoltStyle::Clamp_Segment_Count(Params.SegmentCount);
	Params.Lifetime = Lifetime;
	Params.Iterations = EBoltStyle::Clamp_Iterations(Params.Iterations);
	Params.Deviation = EBoltStyle::Clamp_Deviation(Params.Deviation);

	ActiveBolts.Add(this);

	LightSourceClass::Register_Laser_Light(
		start,
		end,
		static_cast<int>(Params.Colors[0].R) * 4,
		static_cast<int>(Params.Colors[0].G) * 4,
		static_cast<int>(Params.Colors[0].B) * 4,
		std::max(1, Lifetime)
	);
}

EBoltDrawClass::~EBoltDrawClass(void)
{
	ActiveBolts.Delete(this);
}

EBoltDrawClass * EBoltDrawClass::Create(Coord start, Coord end, int zadjust, WeaponTypeClass const & weapon)
{
	if (!EBoltStyle::Should_Spawn(weapon.IsElectricBolt, weapon.EBoltLifetime)) {
		return nullptr;
	}

	EBoltStyle::BoltParams params;
	params.SegmentCount = EBoltStyle::Clamp_Segment_Count(weapon.EBoltSegmentCount);
	params.Lifetime = EBoltStyle::Clamp_Lifetime(weapon.EBoltLifetime);
	params.Iterations = EBoltStyle::Clamp_Iterations(weapon.EBoltIterations);
	params.Deviation = EBoltStyle::Clamp_Deviation(weapon.EBoltDeviation);
	params.Colors[0] = To_Rgb(weapon.EBoltColor1);
	params.Colors[1] = To_Rgb(weapon.EBoltColor2);
	params.Colors[2] = To_Rgb(weapon.EBoltColor3);

	std::uint32_t const seq = _NextBoltSeed++;
	std::uint32_t const noise = static_cast<std::uint32_t>(NonCriticalRandomNumber());
	std::uint32_t const seed = (noise ^ (seq * 2654435761u)) | 1u;

	return new EBoltDrawClass(start, end, zadjust, params, seed);
}

void EBoltDrawClass::All_Clear(void)
{
	while (ActiveBolts.Count() > 0) {
		delete ActiveBolts[0];
	}
}

void EBoltDrawClass::AI(void)
{
	++Age;
	if (EBoltStyle::Is_Expired(Age, Lifetime)) {
		delete this;
	}
}

void EBoltDrawClass::Update_All(void)
{
	for (int i = ActiveBolts.Count() - 1; i >= 0; --i) {
		ActiveBolts[i]->AI();
	}
}

void EBoltDrawClass::Draw_All(void)
{
	for (int i = ActiveBolts.Count() - 1; i >= 0; --i) {
		ActiveBolts[i]->Draw_It();
	}
}

void EBoltDrawClass::Draw_It(void) const
{
	if (ShaderFX::Electric_Bolt(*this)) {
		return;
	}
	if (Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(Start) && Map.Is_Fogged_Apparent(End)) {
		return;
	}

	float const intensity = EBoltStyle::Fade_Intensity(Age, Lifetime);
	if (intensity <= 0.0f) {
		return;
	}

	EBoltStyle::Point3 const start_pt{Start.X, Start.Y, Start.Z};
	EBoltStyle::Point3 const end_pt{End.X, End.Y, End.Z};
	std::uint32_t const frame_seed = Seed ^ (static_cast<std::uint32_t>(Age) * 0x9E3779B9u);
	std::vector<EBoltStyle::Polyline> const lines = EBoltStyle::Generate_Lines(start_pt, end_pt, Params, frame_seed);

	int const start_z = ZAdjust - TacticalMap->Z_Lepton_To_Pixel(Start.Z) - 2;
	int const end_z = -TacticalMap->Z_Lepton_To_Pixel(End.Z) - 2;

	for (EBoltStyle::Polyline const & poly : lines) {
		if (poly.Points.size() < 2) {
			continue;
		}
		RGBClass color = To_RGBClass(poly.Color);
		bool const has_r = color.Get_Red() > 0;
		bool const has_g = color.Get_Green() > 0;
		bool const has_b = color.Get_Blue() > 0;
		int const hicolor = DSurface::Build_Hicolor_Pixel(color.Get_Red(), color.Get_Green(), color.Get_Blue());
		std::size_t const seg_count = poly.Points.size() - 1;

		for (std::size_t i = 0; i < seg_count; ++i) {
			EBoltStyle::Point3 const & a3 = poly.Points[i];
			EBoltStyle::Point3 const & b3 = poly.Points[i + 1];
			Point2D p0;
			Point2D p1;
			TacticalMap->Coord_To_Pixel(Coord(a3.X, a3.Y, a3.Z), p0);
			TacticalMap->Coord_To_Pixel(Coord(b3.X, b3.Y, b3.Z), p1);

			Video_Ui_Scope_Line(p0.X + TacticalRect.X, p0.Y + TacticalRect.Y, p1.X + TacticalRect.X, p1.Y + TacticalRect.Y, 6);

			int const z0 = start_z + static_cast<int>((static_cast<long long>(end_z - start_z) * static_cast<long long>(i)) / static_cast<long long>(seg_count));
			int const z1 = start_z + static_cast<int>((static_cast<long long>(end_z - start_z) * static_cast<long long>(i + 1)) / static_cast<long long>(seg_count));

			if (Options.DetailLevel != 0) {
				LogicalSurface->Draw_Depth_Antialiased_Line(TacticalRect, p0, p1, color, z0, z1, false, has_r, has_g, has_b, intensity);
			} else {
				LogicalSurface->Draw_Depth_Shaded_Line(TacticalRect, p0, p1, hicolor, z0, z1, false);
			}
		}
	}
}
