// TC32 true-colour sidecar glue (COPY under modernization\truecolor32\work; not live source).
#pragma once

#include "rect.h"
#include "draw.hh"
#include "zgrad.hh"

class Surface;
class ConvertClass;
class ShapeSet;

// Called from MixFileClass after an SHP was retrieved: finds and validates E1.TC32 style sidecars.
void Tc32_On_Shp_Retrieved(char const * filename, void const * shp_memory);

// For art loaded outside Retrieve: finds the sidecar of an SHP just loaded, loose as above or else in a MIX file.
void Tc32_On_Shp_Loaded(char const * filename, void const * shp_memory);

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
