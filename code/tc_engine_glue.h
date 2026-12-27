// TC32 true-colour sidecar glue (COPY under modernization\truecolor32\work; not live source).
#pragma once

#include "rect.h"
#include "draw.hh"
#include "zgrad.hh"

#include <cstdint>
#include <optional>

class Surface;
class ConvertClass;
class ShapeSet;
namespace tc32 { struct TcLight; class TcSprite; }

// Resolves TC32 lighting scales for a drawer: LightConvertClass's own TcLighting, or neutral
// NUM_INTENSITY_LEVELS lighting for TiberiumDrawer (blossom trees, veins).
tc32::TcLight const * Tc32_Resolve_Lighting(ConvertClass const * convert);

// Whether the HD artwork is drawn: the option is on and the visual mode is not Classic 1999. Everything that draws an HD picture or
// goes with one asks this, so that no object is drawn half in one art and half in the other.
bool Tc32_Is_Shown(void);

// Called from MixFileClass after an SHP was retrieved: finds and validates E1.TC32 style sidecars.
void Tc32_On_Shp_Retrieved(char const * filename, void const * shp_memory);

// For art loaded outside Retrieve: finds the sidecar of an SHP just loaded, loose as above or else in a MIX file.
void Tc32_On_Shp_Loaded(char const * filename, void const * shp_memory);

// Before the memory of an SHP is given back: the next file at the same address must not find its sidecar.
void Tc32_On_Shp_Freed(void const * shp_memory);

// The same for art that goes with its map: its plain sidecar is given back too, at the start of the next frame (Tc32_Release_Unused).
void Tc32_Drop_Twin(void const * shp_memory);

// For a type that is another type's art file in other colours, which HD art of that file cannot follow (blue Tiberium): the art at
// an address of its own, where only HD art named after the type stands in for it. The file's own memory while there is no HD art.
void const * Tc32_Own_Copy(char const * type_name, char const * filename, void const * shp_memory);

// The true-colour art a loaded SHP is drawn from now, or null: none while [Video] HdArtwork is off,
// its HD art with the Modern HD look, else its plain sidecar.
tc32::TcSprite const * Tc32_Sprite(ShapeSet const * shapefile);

// How many pictures a loaded SHP has now: its HD art and the further forms of it (tc32::TcRegistry::BindForms), 1 without any.
int Tc32_Forms(ShapeSet const * shapefile);

// While it lives, Tc32_Sprite gives this form of every picture that has further ones. For all that is drawn of one thing.
class Tc32FormScope
{
	public:
		explicit Tc32FormScope(int form);
		~Tc32FormScope(void);

		Tc32FormScope(Tc32FormScope const &) = delete;
		Tc32FormScope & operator=(Tc32FormScope const &) = delete;

	private:
		int Before;
};

// Gives back the HD art of theatres the map in play does not build on, and every sidecar while [Video] HdArtwork is off; the Classic 1999
// mode alone keeps them. For the start of a frame.
// True when art went: whoever knows its frames by their address must forget them.
bool Tc32_Release_Unused(void);

// Is this picture made for the theatre being played, and not one that every theatre shares?
bool Tc32_Is_Theater_Art(tc32::TcSprite const & sprite);

// Where NAME.SHP has several true-colour looks (NAME.TC32, NAME_2.TC32, ...), everything asked or drawn during the life
// of this object is about the look of the game object with this number (Fetch_ID). Outside of one it is NAME.TC32.
// For drawing only: the look follows from the number alone and is neither saved nor synchronized.
class Tc32WearerScope
{
public:
    explicit Tc32WearerScope(int id);
    ~Tc32WearerScope();
    Tc32WearerScope(Tc32WearerScope const &) = delete;
    Tc32WearerScope & operator=(Tc32WearerScope const &) = delete;

private:
    std::optional<uint32_t> Before;
};

// The look of this SHP that the game object with this number wears (Fetch_ID): 0 for NAME.TC32, 1 for NAME_2.TC32.
int Tc32_Look_Of(ShapeSet const * shapefile, int id);
// How many it has; 0 without a picture or while the HD artwork is not shown.
int Tc32_Looks(ShapeSet const * shapefile);

// For an SHP whose further looks are SHPs of their own: NAME_2.TC32 is not a look of NAME.SHP then.
void Tc32_Keep_First_Look(ShapeSet const * shapefile);

// For a picture a type loads when it is first wanted and frees again (Free_Demand_Loaded_Shape): its sidecar is read when it is
// first drawn with the HD artwork on. Some are only measured, and a build-up's sidecar is some 20 MB.
void Tc32_On_Shp_Demand_Loaded(char const * filename, void const * shp_memory);

// Whether the HD artwork is drawn (Tc32_Is_Shown) and this picture has a sidecar.
bool Tc32_Has_Twin(void const * shp_memory);

// Leaves this picture's sidecar out for the session, because a file it belongs with is missing.
void Tc32_Refuse_Twin(char const * filename);

// Called from Draw_Shape. Returns true when the TC32 path drew (or intentionally drew nothing) the frame;
// false means "legacy path must draw this frame" (per-frame fallback).
bool Tc32_Try_Draw_Shape(Surface & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                         int base_x, int base_y, Rect const & window, ShapeFlags_Type flags,
                         int height_offset, ZGradientType zgrad, int intensity, ShapeSet const * z_shapefile);

// The same decision as Tc32_Try_Draw_Shape without drawing anything: true exactly when it
// would return true. Used when the GPU world view draws the frame instead of the CPU. A frame drawn
// with a z-shape is accepted here (the GPU pass reads the z-shape for it); the CPU draws its 8-bit frame.
bool Tc32_Would_Draw_Shape(Surface const & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum,
                           ShapeFlags_Type flags, ShapeSet const * z_shapefile);

// Will a true-colour picture be drawn for this frame of a vehicle or an infantryman, its body or its shadow frame?
// drawer is what the object is drawn with (TechnoClass::Object_Converter).
bool Tc32_Will_Draw(ConvertClass * drawer, ShapeSet const * shapefile, int shapenum, bool shadow);
