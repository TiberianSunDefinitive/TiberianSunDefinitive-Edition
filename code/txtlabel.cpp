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

/* $Header: /CounterStrike/TXTLABEL.CPP 1     3/03/97 10:26a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : TXTLABEL.H                                                   *
 *                                                                                             *
 *                   Programmer : Bill Randolph                                                *
 *                                                                                             *
 *                   Start Date : 02/06/95                                                     *
 *                                                                                             *
 *                  Last Update : February 6, 1995 [BR]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   TextLableClass::Draw_Me -- Graphical update routine                                       *
 *   TextLableClass::TextLabelClass -- Constructor                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "txtlabel.h"

#include "_palette.h"
#include "_surface.h"
#include "_uicontrol.h"
#include "dialog.h"
#include "dsurface.h"
#include "font.h"
#include "globals.h"
#include "goptions.h"
#include "scheme.h"
#include "textlabelstyle.h"
#include "uicontrol.h"
#include "vector.h"

#include <cstring>


/***********************************************************************************************
 * TextLableClass::TextLabelClass -- Constructor                                               *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      txt         pointer to text buffer to print from                                       *
 *      x            x-coord for text printing                                                 *
 *      y            y-coord for text printing                                                 *
 *      color         color to print in                                                        *
 *      style         style to print (determines the meaning of x & y)                         *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
TextLabelClass::TextLabelClass(char *txt, int x, int y, int color, TextPrintType style) :
	BASECLASS(x, y, 1, 1, 0, 0),
	Text(txt),
	Color(color),
	Style(style),
	UserData1(0),
	UserData2(0),
	PixWidth(-1)
{

}


/***********************************************************************************************
 * TextLableClass::Draw_Me -- Graphical update routine                                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      forced      true = draw regardless of the current redraw flag state                    *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = gadget was redrawn, false = wasn't                                              *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
int TextLabelClass::Draw_Me(int forced)
{
	if (BASECLASS::Draw_Me(forced)) {
		TextPrintType const style = TextLabelStyle::Apply_Outline(Style, UIControls.IsTextLabelOutline);
		int const trans = TextLabelStyle::Clamp_Transparency(UIControls.TextLabelBackgroundTransparency);
		int back = Options.TextBackgroundColor;

		if (TextLabelStyle::Use_Translucent_Background(trans)) {
			back = TBLACK;
			if (Text != NULL && Text[0] != '\0') {
				FontClass * font = Font_From_TPF(style);
				if (font != NULL) {
					Rect bounds;
					font->String_Pixel_Bounds(Text, bounds);
					std::size_t const len = std::strlen(Text);
					bool const trailing_space = (len > 0 && Text[len - 1] == ' ');
					int const space_w = trailing_space ? font->Char_Pixel_Width(' ') : 0;
					Rect const surf_rect = LogicalSurface->Get_Rect();
					TextLabelStyle::RectBox const box = TextLabelStyle::Compute_Background_Rect(
						X, Y, bounds.Width, bounds.Height, PixWidth, style,
						surf_rect.X, surf_rect.Y, surf_rect.Width, surf_rect.Height,
						trailing_space, space_w);
					if (box.Is_Valid()) {
						RGBClass const bg_rgb = (Options.TextBackgroundColor > 0 && Options.TextBackgroundColor < 256)
							? GamePalette[Options.TextBackgroundColor]
							: RGBClass(0, 0, 0);
						LogicalSurface->Fill_Rect_Trans(Rect(box.X, box.Y, box.Width, box.Height), bg_rgb, static_cast<unsigned int>(trans));
					}
				}
			}
		}

		if (PixWidth == -1) {
			Simple_Text_Print(Text, *LogicalSurface, LogicalSurface->Get_Rect(), Point2D(X, Y), ColorSchemes[Color], back, style, 1);
		} else {
			Conquer_Clip_Text_Print(Text, *LogicalSurface, LogicalSurface->Get_Rect(), Point2D(X, Y), ColorSchemes[Color], back, style, PixWidth);
		}
		return(true);
	}
	return(false);
}
