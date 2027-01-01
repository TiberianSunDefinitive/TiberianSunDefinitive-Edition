/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Commando/Library/Draw.cpp                                  $*
 *                                                                                             *
 *                      $Author:: Greg_h                                                      $*
 *                                                                                             *
 *                     $Modtime:: 7/22/97 11:37a                                              $*
 *                                                                                             *
 *                    $Revision:: 1                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Blit_Block -- Blit a block of data to the surface.                                        *
 *   Draw_Shape -- Draw a shape to the surface.                                                *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "draw.h"

#include "blit.h"
#include "bsurface.h"
#include "convert.h"
#include "shapeset.h"

#include "zgrad.hh"
#include "tc_engine_glue.h"
#include "gpusprite.h"


/***********************************************************************************************
 * Draw_Shape -- Draw a shape to the surface.                                                  *
 *                                                                                             *
 *    This is the largely general purpose shape drawing routine for the game. All non-voxel    *
 *    shape drawing will pass through this routine.                                            *
 *                                                                                             *
 * INPUT:   surface  -- The destination surface for the draw.                                  *
 *                                                                                             *
 *          convert  -- The converter to use for the pixel transformation.                     *
 *                                                                                             *
 *          shapefile   -- Pointer to the shapefile data block.                                *
 *                                                                                             *
 *          shapenum -- The shape number within the shape file data block specified.           *
 *                                                                                             *
 *          point    -- The draw point for this shape on the destination surface. This point   *
 *                      is relative to the clipping window.                                    *
 *                                                                                             *
 *          window   -- The clipping window to use for this draw.                              *
 *                                                                                             *
 *          flags    -- Shape draw control flags. These flags are used to extract the          *
 *                      proper blitter from the converter object.                              *
 *                                                                                             *
 *          remap    -- Auxiliary remap table used for the draw process. House ownership can   *
 *                      be controlled with this parameter.                                     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/27/1997 JLB : Created.                                                                 *
 *=============================================================================================*/
void Draw_Shape(Surface & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum, Point2D const & point, Rect const & window, ShapeFlags_Type flags, unsigned char const * remap, int height_offset, ZGradientType zgrad, int intensity, ShapeSet const * z_shapefile, int z_shapenum, Point2D z_off)
{
	assert((flags & SHAPE_PREDATOR) == 0);	// Not yet supported.
	if (shapefile == NULL) return;
	assert(shapenum != -1);

	convert.Set_Remap(remap);
	int x = point.X;
	int y = point.Y;
	Rect rect = shapefile->Get_Rect(shapenum);
	int width = shapefile->Get_Width();
	int height = shapefile->Get_Height();

	Point2D zpoint = z_off;
	Rect z_rect;

	if (z_shapefile != NULL) {
		z_rect = z_shapefile->Get_Rect(z_shapenum);
	} else {
		z_rect = RECT_NONE;
	}

	/*
	**	Centered shapes must have their start position adjusted
	**	according to their width and height.
	*/
	if (flags & SHAPE_CENTER) {
		x -= width/2;
		y -= height/2;
	}

	if (z_shapefile != NULL) {
		zpoint -= ((Point2D(width, height) / 2) - Point2D(rect.X, rect.Y));
	}

	/*
	**	Factor the offset of the shape data (logical) into the draw
	**	position. Since the actual embedded shape pixels have no
	**	(transparent) offset, remove the offset coefficient.
	*/
	const int tc_base_x = x;
	const int tc_base_y = y;
	x += rect.X;
	y += rect.Y;
	rect.X = 0;
	rect.Y = 0;

	if (z_shapefile != NULL) {
		zpoint.X += z_rect.X;
		zpoint.Y += z_rect.Y;
	}

	/*
	**	If the remap table supplied is not NULL, then set the remap flag so that
	**	the appropriate blitter will be selected.
	*/
	if (remap != NULL) {
		flags = ShapeFlags_Type(flags | SHAPE_REMAP);
	}

	// Shadow-mode GPU sprite pass: off unless a compare is asked for (see gpusprite.h).
	if (GpuSprite_Active) {
		/*
		 * Slice 2 of the GPU world view: when the GPU shows this draw, the CPU leaves its pixels
		 * out. Whether the TC32 sidecar would have drawn it is still asked (without drawing), so
		 * the GPU draws the same art the CPU would have.
		 */
		if (GpuSprite_Record_Shape(surface, convert, shapefile, shapenum, x, y, window, (unsigned int)flags, remap, height_offset, (int)zgrad, intensity, z_shapefile, z_shapenum, zpoint.X, zpoint.Y)) {
			/*
			 * The picture, frame and lighting are resolved once and handed on, rather than looked
			 * up again by the record. Nothing resolved: the 8-bit record just made stands.
			 */
			Tc32Resolved tc;
			if (Tc32_Resolve_Shape(surface, convert, shapefile, shapenum, flags, tc)) {
				GpuSprite_Record_Tc32_Resolved(shapefile, shapenum, tc_base_x, tc_base_y, window, tc.Sprite, tc.Frame, tc.Light);
			}
			return;
		}
	}

	/*
	**	TC32 true-colour sidecar: draws this frame from the 32-bit art when one exists for it;
	**	otherwise falls through to the legacy 8-bit path (per-frame fallback).
	*/
	if (Tc32_Try_Draw_Shape(surface, convert, shapefile, shapenum, tc_base_x, tc_base_y, window, flags, height_offset, zgrad, intensity, z_shapefile)) {
		if (GpuSprite_Active) {
			GpuSprite_Record_Tc32(shapefile, shapenum, tc_base_x, tc_base_y, window);
		}
		return;
	}

	/*
	**	Blit the pixels according to the flags specified and whether this is
	**	an RLE compressed shape. RLE compression uses different blitter routines
	**	than the normal method.
	*/
	BSurface const shape(rect.Width, rect.Height, 1, (void *)shapefile->Get_Data(shapenum));
	BSurface * z_shape = z_shapefile ? new BSurface(z_rect.Width, z_rect.Height, 1, z_shapefile->Get_Data(z_shapenum)) : NULL;
	if (shapefile->Is_RLE_Compressed(shapenum)) {
		RLEBlitter const * blitter = convert.RLEBlitter_From_Flags(flags);
		if (blitter != NULL) {
			RLE_Blit(surface, window, Rect(x, y, rect.Width, rect.Height), shape, rect, rect, *blitter, height_offset, zgrad, intensity, 0, z_shape, zpoint);
		}
	} else {
		Blitter const * blitter = convert.Blitter_From_Flags(flags);
		if (blitter != NULL) {
			Bit_Blit(surface, window, Rect(x, y, rect.Width, rect.Height), shape, shape.Get_Rect(), rect, *blitter, height_offset, zgrad, intensity, 0);
		}
	}

	if (z_shape != NULL) {
		delete z_shape;
	}
}


/***********************************************************************************************
 * Blit_Block -- Blit a block of data to the surface.                                          *
 *                                                                                             *
 *    This function serves as a wrapper to the normal Bit_Blit function. It is used to control *
 *    the blitter according to remap parameter specified.                                      *
 *                                                                                             *
 * INPUT:   surface  -- The destination surface of this blit.                                  *
 *                                                                                             *
 *          convert  -- The convert class for pixel transformation.                            *
 *                                                                                             *
 *          source   -- The source surface to blit from.                                       *
 *                                                                                             *
 *          sourcerect  -- The source rectangle within the source surface to blit from.        *
 *                                                                                             *
 *          point    -- The draw point of this blit (upper left corner).                       *
 *                                                                                             *
 *          window   -- The clipping window for this blit. The destination rectangle is        *
 *                      relative  to this clipping window.                                     *
 *                                                                                             *
 *          remap    -- The remapping table pointer (optional) to be used for ownership        *
 *                      remapping control.                                                     *
 *                                                                                             *
 *          blitter  -- Preexisting blitter to use. If this parameter is NULL, then a blitter  *
 *                      object is created from the convert object supplied.                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/27/1997 JLB : Created.                                                                 *
 *=============================================================================================*/
void Blit_Block(Surface & surface, ConvertClass & convert, Surface const & source, Rect const & sourcerect, Point2D const & point, Rect const & window, unsigned char const * remap, Blitter const * blitter, int height_offset, ZGradientType zgrad, int intensity, int unknown)
{
	convert.Set_Remap(remap);

	if (blitter == NULL) {
		blitter = convert.Blitter_From_Flags((remap != NULL) ? SHAPE_REMAP : SHAPE_NORMAL);
	}

	// GPU world view, slice 2: a block the GPU shows is not blitted by the CPU.
	if (GpuSprite_Active) {
		if (GpuSprite_Record_Bit_Blit(surface, convert, blitter, remap, window, Rect(point.X, point.Y, sourcerect.Width, sourcerect.Height), source, source.Get_Rect(), sourcerect, height_offset, (int)zgrad, intensity)) {
			return;
		}
	}

	/*
	**	Submit the image to the destination surface.
	*/
	Bit_Blit(surface, window, Rect(point.X, point.Y, sourcerect.Width, sourcerect.Height), source, source.Get_Rect(), sourcerect, *blitter, height_offset, zgrad, intensity, unknown);
}
