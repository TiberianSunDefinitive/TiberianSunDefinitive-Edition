/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "voxdrsys.h"

#include "_voxel.h"
#include "bsurface.h"
#include "stbuffer.h"
#include "voxel.h"
#include "voxlib.h"
#include "voxtc.h"
#include "wwfile.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <iterator>
#include <vector>

BOOL VoxelDrawSystem::EnableLighting;
BOOL VoxelDrawSystem::EnableZBuffer;

unsigned char VoxelDrawBuffer[VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT * VOXEL_BITMAP_BPP];
BSurface VoxelSurface(VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT, VOXEL_BITMAP_BPP, VoxelDrawBuffer);

unsigned char VoxelDrawZBuffer[VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT * VOXEL_BITMAP_BPP];
BSurface VoxelZSurface(VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT, VOXEL_BITMAP_BPP, VoxelDrawZBuffer);

Vector3 MinVoxelBounds;
Vector3 MaxVoxelBounds;

VoxelRenderStruct VoxelRenderData[64];
VoxelShadowRenderStruct VoxelShadowRenderData[64];

int VoxelRenderDataCount;
int VoxelShadowRenderDataCount;

RGBStruct VoxelRGBColors[VOXEL_PALETTE_SIZE];
unsigned short Voxel16BitColors[VOXEL_PALETTE_SIZE];
unsigned char VoxelPaletteTranslateTable[MAX_PALETTE_LOOKUP_ENTRIES][VOXEL_PALETTE_SIZE];

int VPLRemapStart;
int VPLRemapEnd;
extern int VPLLUTCount;	// Defined in voxlib.cpp so the standalone voxel tests link.
int VPLUnused;

unsigned char Voxel256Array[VOXEL_PALETTE_SIZE];

/*
 * Render-only: the light handed to the last Precalculate_Light, in the space the object
 * transforms map into (view space), kept so that Prep_For_Object can carry it into each
 * section's own space. It is consumed by Render, so a later render that skips
 * Precalculate_Light falls back to the classic single table.
 */
static Vector3 _ViewLight;
static bool _ViewLightValid = false;


/// <summary>
/// Loads the voxel palette library from a file.
/// This routine is called at startup to read VOXELS.VPL, which supplies both the palette
/// every voxel model is colored from and the lookup tables the drawing routines shade
/// with.
/// </summary>
/// <param name="file">The palette library file to read.</param>
/// <returns>Returns with zero if the library was read, or one if the file let us down.</returns>
int VoxelDrawSystem::Load_VPL_File(FileClass & file)
{
	VoxelPaletteLibrary vpl(VoxelRGBColors, VoxelPaletteTranslateTable);
	int result = vpl.Read_File(file);
	VPLRemapStart = vpl.Header.RemapStart;
	VPLRemapEnd = vpl.Header.RemapEnd;
	VPLLUTCount = vpl.Header.LUTCount;
	VPLUnused = vpl.Header.Unused;
	VoxelTc::PaletteSerial++;	/// True-colour shade fit and images follow the new VPL.
	return(result);
}


/// <summary>
/// Builds the identity voxel remap ramp.
/// This routine fills the 256 entry table that can be handed to the voxel drawing routines
/// when no remapping at all is wanted, since every index maps to itself.
/// </summary>
void VoxelDrawSystem::Init_256_Array(void)
{
	for (int i = 0; i < (int)sizeof(Voxel256Array); i++) {
		Voxel256Array[i] = i;
	}
}


/// <summary>
/// Converts the voxel palette into hicolor pixels.
/// This routine is called once the palette library has been loaded, to build the table of
/// screen ready colors that the voxel drawing routines write through. The shift pairs
/// describe where each component sits in a destination pixel.
/// </summary>
/// <param name="red_left">The count of low bits to discard from the red component.</param>
/// <param name="red_right">The bit position of red within the destination pixel.</param>
/// <param name="green_left">The count of low bits to discard from the green component.</param>
/// <param name="green_right">The bit position of green within the destination pixel.</param>
/// <param name="blue_left">The count of low bits to discard from the blue component.</param>
/// <param name="blue_right">The bit position of blue within the destination pixel.</param>
void VoxelDrawSystem::Convert_Voxel_Colors(int red_left, int red_right, int green_left, int green_right, int blue_left, int blue_right)
{
	for (unsigned i = 0; i < VOXEL_PALETTE_SIZE; i++) {
		unsigned char red = VoxelRGBColors[i].Red;
		unsigned char green = VoxelRGBColors[i].Green;
		unsigned char blue = VoxelRGBColors[i].Blue;
		Voxel16BitColors[i] = (((red >> red_left) << red_right) | ((green >> green_left) << green_right) | ((blue >> blue_left) << blue_right));
	}
}


/// <summary>
/// Fetches the raw pixel memory of the voxel drawing surface.
/// This is the very memory the drawing surface is built over, handed out for code that
/// would rather touch the pixels itself than go through the surface.
/// </summary>
unsigned char *VoxelDrawSystem::Get_Surface_Buffer(void)
{
	return(VoxelDrawBuffer);
}


/// <summary>
/// Fetches the surface that voxels are drawn into.
/// Callers blit out of this surface once Render has composed the object onto it.
/// </summary>
Surface * VoxelDrawSystem::Get_Surface(void)
{
	return(&VoxelSurface);
}


/// <summary>
/// Precalculates the voxel shading table.
/// This routine builds the lookup that the drawing routines shade each voxel through,
/// indexed by the model's normal set. The light is rotated out of the transform it was
/// given in, so the table holds for the object rather than for the world.
/// </summary>
/// <param name="info">The layer info variant whose normal set the table is built for.</param>
/// <param name="light_transform">The transform the light direction is expressed in.</param>
/// <remarks>Call this routine before preparing the objects; every object drawn in the frame
/// shades through the one table it builds.</remarks>
void VoxelDrawSystem::Precalculate_Light(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & light_transform, Vector3 const & light)
{
	Matrix3D light_transform_inv = Matrix3D::Orthogonal_Inverse(light_transform);
	Vector3 light_tr = light_transform_inv.Rotate_Vector(light);
	int normal_type = voxlib->Get_Layer_Info(layer, info).NormalType;
	Precalculate_Normal_Lookup(light_tr, normal_type);

	/*
	 * Remember the light so that each section can be shaded in its own space and through its
	 * own normal table (see Prep_For_Object / VoxelLibrary::Render_Object).
	 */
	_ViewLight = light;
	_ViewLightValid = true;
}


/// <summary>
/// Precalculates the voxel shading table, with a specular highlight.
/// This routine builds the lookup that the drawing routines shade each voxel through,
/// indexed by the model's normal set. Use this overload for a model that should catch a
/// highlight from the viewer's direction as well as the plain diffuse light.
/// </summary>
/// <param name="info">The layer info variant whose normal set the table is built for.</param>
/// <param name="light_transform">The transform the light direction is expressed in.</param>
/// <param name="view_transform">The transform the viewer direction is expressed in.</param>
/// <param name="specular_strength">How hot the specular highlight should burn.</param>
/// <remarks>Call this routine before preparing the objects; every object drawn in the frame
/// shades through the one table it builds.</remarks>
void VoxelDrawSystem::Precalculate_Light(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & light_transform, Matrix3D const & view_transform, Vector3 const & light, float specular_strength)
{
	Matrix3D light_transform_inv = Matrix3D::Orthogonal_Inverse(light_transform);
	Matrix3D view_transform_inv = Matrix3D::Orthogonal_Inverse(view_transform);
	Vector3 light_tr = light_transform_inv.Rotate_Vector(light);
	Vector3 viewer_tr = view_transform_inv.Rotate_Vector(Vector3(0, 0, 1));
	int normal_type = voxlib->Get_Layer_Info(layer, info).NormalType;
	Precalculate_Normal_Lookup(light_tr, viewer_tr, specular_strength, normal_type);

	/// The specular table is not rebuilt per section; keep the classic single table.
	_ViewLightValid = false;
}


/// <summary>
/// Clears the voxel buffers ready for a fresh draw.
/// This routine throws away whatever was prepared for the previous draw and erases the
/// drawing and depth buffers behind it. It opens every voxel drawing sequence.
/// </summary>
/// <remarks>Forget this routine and the previous object is still sitting in the buffer.</remarks>
void VoxelDrawSystem::Reset(void)
{
	VoxelRenderDataCount = 0;
	VoxelShadowRenderDataCount = 0;

	/* Cached images must never retain a pixel outside a previous render's bounds. */
	Clear_Buffer();
	if (VoxelDrawSystem::EnableZBuffer) {
		Clear_Z_Buffer();
	}

	/// True-colour plane (voxtc.h): only what the last renders wrote is cleared.
	if (VoxelTc::DirtyLow <= VoxelTc::DirtyHigh) {
		VoxelTc::Clear_Plane();
	}
	VoxelTc::Spoiled = false;
	VoxelTc::Valid = false;

	MinVoxelBounds = Vector3(10000, 10000, 10000);
	MaxVoxelBounds = Vector3(-10000, -10000, -10000);
}


/// <summary>
/// Prepares one voxel object's shadow for the next render.
/// This routine flattens the model's bounding box onto the ground and slides it along the
/// light vector, which gives the render list the quadrilateral to smear the shadow across.
/// </summary>
/// <param name="info">The layer info variant of the model to cast the shadow from.</param>
/// <param name="camera">The camera transform to view the flattened shadow through.</param>
/// <param name="motion">The object's own transform.</param>
/// <param name="light">The direction the shadow is thrown in.</param>
/// <remarks>Reset must be called before the first shadow of a frame is prepared.</remarks>
void VoxelDrawSystem::Prep_For_Shadow(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & camera, Matrix3D const & motion, Vector3 const & light)
{
	VoxelLibrary::LayerInfoStruct const & layer_info = voxlib->Get_Layer_Info(layer, info);

	VoxelShadowRenderStruct & data = VoxelShadowRenderData[VoxelShadowRenderDataCount];

	data.VoxLib = voxlib;
	data.Layer = layer;
	data.Info = info;

	for (int i = 0; i < 4; i++) {
		data.ShadowCorner[i] = motion * layer_info.BoxCorner[i];
		data.ShadowCorner[i].Z = 0;
		data.ShadowCorner[i] = camera * data.ShadowCorner[i];
		data.ShadowCorner[i] = data.ShadowCorner[i] + light;
		data.ShadowCorner[i].Y = -data.ShadowCorner[i].Y;

		if (data.ShadowCorner[i].X < MinVoxelBounds.X) {
			MinVoxelBounds.X = data.ShadowCorner[i].X;
		}
		if (data.ShadowCorner[i].Y < MinVoxelBounds.Y) {
			MinVoxelBounds.Y = data.ShadowCorner[i].Y;
		}
		if (data.ShadowCorner[i].X > MaxVoxelBounds.X) {
			MaxVoxelBounds.X = data.ShadowCorner[i].X;
		}
		if (data.ShadowCorner[i].Y > MaxVoxelBounds.Y) {
			MaxVoxelBounds.Y = data.ShadowCorner[i].Y;
		}
	}

	VoxelShadowRenderDataCount++;
}


/// GPU voxels (gpuvoxel.cpp) may name another library to draw a model from. Render-only.
VoxelLibrary * (*VoxelDraw_Resolve_Hook)(VoxelLibrary * library) = nullptr;


/// <summary>
/// Prepares one voxel object for the next render.
/// This routine transforms the model's bounding box into view space and hands it to the
/// render list, growing the bounds that the whole scene will be composed within. Call it
/// once for every layer of the object that should appear.
/// </summary>
/// <param name="info">The layer info variant of the model to draw.</param>
/// <param name="transform">The camera transform combined with the object's own.</param>
/// <remarks>Reset must be called before the first object of a frame is prepared.</remarks>
void VoxelDrawSystem::Prep_For_Object(VoxelLibrary * voxlib, int layer, int info, Matrix3D const & transform)
{
	if (voxlib != nullptr && VoxelDraw_Resolve_Hook != nullptr) {
		voxlib = VoxelDraw_Resolve_Hook(voxlib);
	}
	VoxelLibrary::LayerInfoStruct const & layer_info = voxlib->Get_Layer_Info(layer, info);

	VoxelRenderStruct & data = VoxelRenderData[VoxelRenderDataCount];

	data.MinBounds = Vector3(10000, 10000, 10000);
	data.MaxBounds = Vector3(-10000, -10000, -10000);
	data.Info = info;
	data.Layer = layer;
	data.VoxLib = voxlib;

	/*
	 * Light and sky direction in this section's own space. The normals of a section are
	 * stored in section space, so the light has to go back through the section's full
	 * transform (object, slope, view and the HVA matrix of this frame), not just through the
	 * object's. Westwood built one table from the object transform and layer 0's normal set,
	 * which mis-lights any section that the HVA rotates and any section whose NormalType
	 * differs from layer 0's (TS 36-entry vs RA2 244-entry sets in mixed or ported models).
	 * The HVA matrix can carry a little scale, so the vectors are renormalised.
	 */
	data.HasLight = false;
	if (_ViewLightValid) {
		Matrix3D inv = Matrix3D::Orthogonal_Inverse(transform);
		Vector3 l = inv.Rotate_Vector(_ViewLight);
		Vector3 u = inv.Rotate_Vector(Get_Isometric_View_Matrix().Rotate_Vector(Vector3(0, 0, 1)));
		float const ll = l.Length();
		float const ul = u.Length();
		if (ll > 1e-4f && ul > 1e-4f) {
			float const light_len = _ViewLight.Length();
			data.Light = l * (light_len / ll);	/// Keep the classic light's magnitude.
			data.Up = u * (1.0f / ul);
			data.HasLight = true;
		}
	}

	/*
	 * GPU world view, true colour only: the section's rotation into the view's screen frame for
	 * its normals (voxtc.h NormalViewCode). The view's own z is turned to point at the viewer
	 * (the side the world's up leans to). Render-only; the 8-bit render never reads it.
	 */
	data.HasNormalRot = false;
	if (VoxelTc::Enabled) {
		float const zs = (Get_Isometric_View_Matrix().Rotate_Vector(Vector3(0, 0, 1)).Z < 0.0f) ? -1.0f : 1.0f;
		Matrix3D rot = transform;		// Rotate_Vector is not const.
		Vector3 const ax[3] = {
			rot.Rotate_Vector(Vector3(1, 0, 0)),
			rot.Rotate_Vector(Vector3(0, 1, 0)),
			rot.Rotate_Vector(Vector3(0, 0, 1))
		};
		for (int a = 0; a < 3; a++) {
			data.NormalRot[a * 3 + 0] = ax[a].X;
			data.NormalRot[a * 3 + 1] = ax[a].Y;
			data.NormalRot[a * 3 + 2] = ax[a].Z * zs;
		}
		data.HasNormalRot = true;
	}

	for (int i = 0; i < VOXEL_BOUNDS_COUNT; i++) {
		data.BoxCorner[i] = transform * layer_info.BoxCorner[i];
		data.BoxCorner[i].Y = -data.BoxCorner[i].Y;
		if (data.BoxCorner[i].X < data.MinBounds.X) {
			data.MinBounds.X = data.BoxCorner[i].X;
		}
		if (data.BoxCorner[i].X > data.MaxBounds.X) {
			data.MaxBounds.X = data.BoxCorner[i].X;
		}
		if (data.BoxCorner[i].Y < data.MinBounds.Y) {
			data.MinBounds.Y = data.BoxCorner[i].Y;
		}
		if (data.BoxCorner[i].Y > data.MaxBounds.Y) {
			data.MaxBounds.Y = data.BoxCorner[i].Y;
		}
		if (data.BoxCorner[i].Z < data.MinBounds.Z) {
			data.MinBounds.Z = data.BoxCorner[i].Z;
			data.AnchorCornerIndex = i;
		}
		if (data.BoxCorner[i].Z > data.MaxBounds.Z) {
			data.MaxBounds.Z = data.BoxCorner[i].Z;
		}
	}

	if (data.MinBounds.X < MinVoxelBounds.X) {
		MinVoxelBounds.X = data.MinBounds.X;
	}
	if (data.MinBounds.Y < MinVoxelBounds.Y) {
		MinVoxelBounds.Y = data.MinBounds.Y;
	}
	if (data.MinBounds.Z < MinVoxelBounds.Z) {
		MinVoxelBounds.Z = data.MinBounds.Z;
	}
	if (data.MaxBounds.X > MaxVoxelBounds.X) {
		MaxVoxelBounds.X = data.MaxBounds.X;
	}
	if (data.MaxBounds.Y > MaxVoxelBounds.Y) {
		MaxVoxelBounds.Y = data.MaxBounds.Y;
	}
	if (data.MaxBounds.Z > MaxVoxelBounds.Z) {
		MaxVoxelBounds.Z = data.MaxBounds.Z;
	}

	VoxelRenderDataCount++;
}


/// <summary>
/// Closes single-pixel pinholes in a freshly rendered voxel image.
/// The forward splatter writes each voxel as a 2x1 pair at its projected centre, so at some
/// rotations the stepping leaves isolated empty pixels inside a solid surface, through which
/// the ground shows as a speck. A transparent pixel whose four neighbours are all drawn is
/// such a hole (a real gap in a model is never one pixel enclosed on all four sides at this
/// scale); it takes the colour above it, which is the nearer surface for the iso camera.
/// Render-only and bounded by the drawn region: it runs once per voxel render, which for
/// cached images is once per cache fill.
/// </summary>
static void Fill_Voxel_Pinholes(int x, int y, int width, int height)
{
	int const x0 = std::max(x, 1);
	int const y0 = std::max(y, 1);
	int const x1 = std::min(x + width, VOXEL_BITMAP_WIDTH - 1);
	int const y1 = std::min(y + height, VOXEL_BITMAP_HEIGHT - 1);

	for (int row = y0; row < y1; row++) {
		unsigned char * line = &VoxelDrawBuffer[row * VOXEL_BITMAP_WIDTH];
		unsigned char const * above = line - VOXEL_BITMAP_WIDTH;
		unsigned char const * below = line + VOXEL_BITMAP_WIDTH;
		for (int col = x0; col < x1; col++) {
			if (line[col] == 0 && above[col] != 0 && below[col] != 0 && line[col - 1] != 0 && line[col + 1] != 0) {
				line[col] = above[col];
			}
		}
	}
}


/// <summary>
/// Counts a finished render for the BENCH log and consumes the per-section light, so a
/// following render that does not call Precalculate_Light keeps the classic table.
/// </summary>
static void Count_Render(void)
{
	if (VoxelRenderDataCount > 0) {
		VoxelStats::ObjectRenders++;
	} else if (VoxelShadowRenderDataCount > 0) {
		VoxelStats::ShadowRenders++;
	}
	_ViewLightValid = false;
}


/// <summary>
/// Draws every prepared voxel object into the drawing buffer.
/// This routine finishes the voxel drawing sequence. The shadows go down first, then the
/// objects in depth order, and the caller blits the result out of the voxel surface. This
/// overload serves the voxel animation drawer, which wants the drawn rectangle and the
/// screen offset as loose values rather than as a surface region.
/// </summary>
/// <param name="rect">Filled in with the rectangle of the voxel buffer that was drawn.</param>
/// <param name="x">Filled in with the horizontal screen offset to blit that rectangle at.</param>
/// <param name="y">Filled in with the vertical screen offset to blit that rectangle at.</param>
/// <remarks>Reset must be called, and the objects prepared, before this routine.</remarks>
void VoxelDrawSystem::Render(Rect & rect, int & x, int & y)
{
	static VoxelRenderStruct * render_data[64];

	int index;

	Vector3 center((MaxVoxelBounds.X + MinVoxelBounds.X) * 0.5f, (MaxVoxelBounds.Y + MinVoxelBounds.Y) * 0.5f, (MaxVoxelBounds.Z + MinVoxelBounds.Z) * 0.5f);

	for (index = 0; index < VoxelShadowRenderDataCount; index++) {
		VoxelShadowRenderData[index].VoxLib->Render_Shadow(VoxelShadowRenderData[index], center);
	}

	for (index = 0; index < VoxelRenderDataCount; index++) {
		render_data[index] = &VoxelRenderData[index];
	}

	for (index = 1; index - 1 < VoxelRenderDataCount -1; index++) {
		for (int index2 = index; index2 < VoxelRenderDataCount; index2++) {
			VoxelRenderStruct * first = render_data[index - 1];
			VoxelRenderStruct * second = render_data[index2];

			if (first->MaxBounds.Z > second->MaxBounds.Z) {
				render_data[index - 1] = second;
				render_data[index2] = first;
			}
		}
	}

	if (VoxelDrawSystem::EnableZBuffer) {
		for (index = VoxelRenderDataCount - 1; index >= 0; index--) {
			render_data[index]->VoxLib->Render_Object(*render_data[index], center);
		}
	} else {
		for (index = 0; index < VoxelRenderDataCount; index++) {
			render_data[index]->VoxLib->Render_Object(*render_data[index], center);
		}
	}

	rect.Width = MaxVoxelBounds.X - MinVoxelBounds.X;

	rect.Height = MaxVoxelBounds.Y - MinVoxelBounds.Y;

	rect.Set(VOXEL_BITMAP_WIDTH / 2 - rect.Width / 2, VOXEL_BITMAP_HEIGHT / 2 - rect.Height / 2, rect.Width + 8, rect.Height + 8);

	rect.X -= 4;
	rect.Y -= 4;

	Fill_Voxel_Pinholes(rect.X, rect.Y, rect.Width, rect.Height);

	/// True-colour plane (voxtc.h): usable for an object render whose every section wrote it.
	VoxelTc::Valid = VoxelTc::Enabled && !VoxelTc::Spoiled && VoxelRenderDataCount > 0 && VoxelShadowRenderDataCount == 0;

	Count_Render();

	x = (int)center.X - rect.Width / 2;
	y = (int)center.Y - rect.Height / 2;
}


/// <summary>
/// Draws every prepared voxel object into the drawing buffer.
/// This routine finishes the voxel drawing sequence. The shadows go down first, then the
/// objects in depth order, and the caller blits the result out of the voxel surface.
/// </summary>
/// <returns>Returns with the region drawn -- the rectangle within the voxel buffer, and the
/// point on the screen that it belongs at.</returns>
/// <remarks>Reset must be called, and the objects prepared, before this routine.</remarks>
SurfaceRegion VoxelDrawSystem::Render(void)
{
	static VoxelRenderStruct * render_data[64];

	int index;

	Vector3 center((MaxVoxelBounds.X + MinVoxelBounds.X) * 0.5f, (MaxVoxelBounds.Y + MinVoxelBounds.Y) * 0.5f, (MaxVoxelBounds.Z + MinVoxelBounds.Z) * 0.5f);

	for (index = 0; index < VoxelShadowRenderDataCount; index++) {
		VoxelShadowRenderData[index].VoxLib->Render_Shadow(VoxelShadowRenderData[index], center);
	}

	for (index = 0; index < VoxelRenderDataCount; index++) {
		render_data[index] = &VoxelRenderData[index];
	}

	for (index = 1; index - 1 < VoxelRenderDataCount - 1; index++) {
		for (int index2 = index; index2 < VoxelRenderDataCount; index2++) {
			VoxelRenderStruct * first = render_data[index - 1];
			VoxelRenderStruct * second = render_data[index2];

			if (first->MaxBounds.Z > second->MaxBounds.Z) {
				render_data[index - 1] = second;
				render_data[index2] = first;
			}
		}
	}

	if (VoxelDrawSystem::EnableZBuffer) {
		for (index = VoxelRenderDataCount - 1; index >= 0; index--) {
			render_data[index]->VoxLib->Render_Object(*render_data[index], center);
		}
	} else {
		for (index = 0; index < VoxelRenderDataCount; index++) {
			render_data[index]->VoxLib->Render_Object(*render_data[index], center);
		}
	}

	int width = MaxVoxelBounds.X - MinVoxelBounds.X;
	int height = MaxVoxelBounds.Y - MinVoxelBounds.Y;

	SurfaceRegion region;
	region.Point.X = (int)center.X - (width + 8) / 2;
	region.Point.Y = (int)center.Y - (height + 8) / 2;
	region.Bounds.Width = width + 8;
	region.Bounds.Height = height + 8;
	region.Bounds.X = VOXEL_BITMAP_WIDTH / 2 - width / 2 - 4;
	region.Bounds.Y = VOXEL_BITMAP_HEIGHT / 2 - height / 2 - 4;

	Fill_Voxel_Pinholes(region.Bounds.X, region.Bounds.Y, region.Bounds.Width, region.Bounds.Height);

	/// True-colour plane (voxtc.h): usable for an object render whose every section wrote it.
	VoxelTc::Valid = VoxelTc::Enabled && !VoxelTc::Spoiled && VoxelRenderDataCount > 0 && VoxelShadowRenderDataCount == 0;

	Count_Render();

	return(region);
}


/*
 * GPU voxels (gpuvoxel.h, docs/gpu_voxels.md). Defined in voxlib.cpp.
 */
extern const Vector3 * VoxelNormalTables[];
extern int VoxelNormalTableEntryCount[];


/// <summary>
/// One section as VoxelLibrary::Render_Object prepares it, line for line, up to the drawer
/// call: the same corners, the same rounding to 8.8 fixed point, the same per-section shading
/// table (Precalculate_Normal_Lookup, with the same side effect on the shared tables a CPU
/// render has) and the same view-space normal codes. Nothing is drawn. Returns false when the
/// drawer Render_Object would pick is not the lit, depth-buffer-free one (the only one the GPU
/// path reproduces, and the only one the game uses).
/// </summary>
static bool Prepare_Gpu_Section(VoxelRenderStruct & voxel, Vector3 const & center, VoxelGpuSection & out)
{
	VoxelLibrary::LayerInfoStruct const & layerinfo = voxel.VoxLib->Get_Layer_Info(voxel.Layer, voxel.Info);
	int const orientation = voxel.AnchorCornerIndex;
	if (orientation < 0 || orientation >= VOXEL_BOUNDS_COUNT) {
		return false;
	}

	int funcnum = VoxelRenderOrientations[orientation].Reversed;
	if (VoxelDrawSystem::EnableZBuffer) {
		funcnum |= 2;
	}
	if (VoxelDrawSystem::EnableLighting) {
		funcnum |= 4;
	}
	if (layerinfo.NormalType == 0) {
		funcnum |= 8;
	}
	if (funcnum != 4 && funcnum != 5) {
		return false;
	}

	unsigned char const x_size = layerinfo.XSize;
	unsigned char const y_size = layerinfo.YSize;
	unsigned char const z_size = layerinfo.ZSize;
	if (x_size == 0 || y_size == 0 || z_size == 0) {
		return false;
	}

	Vector3 const & corner_0 = voxel.BoxCorner[VoxelRenderOrientations[orientation].Corner0];
	Vector3 const & corner_x = voxel.BoxCorner[VoxelRenderOrientations[orientation].CornerX];
	Vector3 const & corner_y = voxel.BoxCorner[VoxelRenderOrientations[orientation].CornerY];
	Vector3 const & corner_z = voxel.BoxCorner[VoxelRenderOrientations[orientation].CornerZ];

	auto const fixed = [](double value) -> unsigned short {
		return(static_cast<unsigned short>(static_cast<int>(std::lround(value * 256.0))));
	};

	out.VoxLib = voxel.VoxLib;
	out.Layer = voxel.Layer;
	out.Info = voxel.Info;
	out.Orientation = orientation;
	out.T[0][0] = fixed((double)corner_0.X + 128 - (double)center.X);
	out.T[0][1] = fixed((double)corner_0.Y + 128 - (double)center.Y);
	out.T[1][0] = fixed((corner_x.X - corner_0.X) / (double)x_size);
	out.T[2][0] = fixed((corner_y.X - corner_0.X) / (double)y_size);
	out.T[3][0] = fixed((corner_z.X - corner_0.X) / (double)z_size);
	out.T[1][1] = fixed((corner_x.Y - corner_0.Y) / (double)x_size);
	out.T[2][1] = fixed((corner_y.Y - corner_0.Y) / (double)y_size);
	out.T[3][1] = fixed((corner_z.Y - corner_0.Y) / (double)z_size);

	/*
	 * Height over the origin in screen pixels: the world up axis in the view frame (u, y up)
	 * measures the world height; its screen rows are that height times u.y. BoxCorner.Y is
	 * already flipped to screen down.
	 */
	Vector3 const up = Get_Isometric_View_Matrix().Rotate_Vector(Vector3(0, 0, 1));
	auto const lift = [&up](Vector3 const & c) -> double {
		return (4.0 / 3.0) * (double)up.Y * ((double)c.X * up.X - (double)c.Y * up.Y + (double)c.Z * up.Z);
	};
	double const lift_0 = lift(corner_0);
	out.Lift[0] = float(lift_0);
	out.Lift[1] = float((lift(corner_x) - lift_0) / (double)x_size);
	out.Lift[2] = float((lift(corner_y) - lift_0) / (double)y_size);
	out.Lift[3] = float((lift(corner_z) - lift_0) / (double)z_size);

	if (VoxelDrawSystem::EnableLighting && voxel.HasLight && layerinfo.NormalType != 0 && layerinfo.NormalType <= 4) {
		Precalculate_Normal_Lookup(voxel.Light, voxel.Up, layerinfo.NormalType);
		VoxelStats::SectionRelights++;
	}

	std::memset(VoxelTc::NormalViewCode, 0, sizeof(VoxelTc::NormalViewCode));
	if (VoxelTc::Enabled && voxel.HasNormalRot && layerinfo.NormalType >= 1 && layerinfo.NormalType <= 4) {
		Vector3 const * table = VoxelNormalTables[layerinfo.NormalType];
		int const count = std::min(VoxelNormalTableEntryCount[layerinfo.NormalType], VOXEL_PALETTE_SIZE);
		float const * m = voxel.NormalRot;
		for (int i = 0; i < count && table != NULL; i++) {
			Vector3 const & n = table[i];
			VoxelTc::NormalViewCode[i] = VoxelTc::Normal_Code(
				m[0] * n.X + m[3] * n.Y + m[6] * n.Z,
				m[1] * n.X + m[4] * n.Y + m[7] * n.Z,
				m[2] * n.X + m[5] * n.Y + m[8] * n.Z);
		}
	}

	/*
	 * Per normal index, what Draw_Voxel_Tc_Plane writes (row, shade code with its staleness
	 * guard) turned into the voxel page's texel bytes as gpusprite.cpp Voxel_Tc_Place does.
	 */
	uint16_t const * const scale = VoxelTc::Scale_Table();
	for (int n = 0; n < VOXEL_PALETTE_SIZE; n++) {
		unsigned int const row = VoxelNormalTranslateTable[n];
		int code = VoxelTc::NormalShadeCode[n];
		int const banded = int(row) * VoxelTc::SHADE_STEPS;
		if (code > banded + VoxelTc::SHADE_STEPS || code < banded - VoxelTc::SHADE_STEPS) {
			code = banded;
		}
		if (code >= VoxelTc::SHADE_UNITY) {
			code = VoxelTc::SHADE_UNITY - 1;
		}
		unsigned int const s = scale[code];
		out.Shade[n] = (row & 0xFFu) | ((s >> 8) << 8) | ((s & 0xFFu) << 16) | (unsigned(VoxelTc::NormalViewCode[n]) << 24);
	}
	return true;
}


void VoxelDrawSystem::Reset_Gpu(void)
{
	VoxelRenderDataCount = 0;
	VoxelShadowRenderDataCount = 0;
	VoxelTc::Valid = false;
	MinVoxelBounds = Vector3(10000, 10000, 10000);
	MaxVoxelBounds = Vector3(-10000, -10000, -10000);
}


bool VoxelDrawSystem::Render_Gpu(VoxelGpuRender & out)
{
	static VoxelRenderStruct * render_data[64];

	out.Count = 0;
	bool ok = VoxelShadowRenderDataCount == 0 && VoxelRenderDataCount > 0 && VoxelRenderDataCount <= VoxelGpuRender::MAX_SECTIONS && !VoxelDrawSystem::EnableZBuffer;

	Vector3 center((MaxVoxelBounds.X + MinVoxelBounds.X) * 0.5f, (MaxVoxelBounds.Y + MinVoxelBounds.Y) * 0.5f, (MaxVoxelBounds.Z + MinVoxelBounds.Z) * 0.5f);

	int index;
	for (index = 0; index < VoxelRenderDataCount; index++) {
		render_data[index] = &VoxelRenderData[index];
	}

	/// The same exchange sort as Render, so equal depths keep the same order.
	for (index = 1; index - 1 < VoxelRenderDataCount - 1; index++) {
		for (int index2 = index; index2 < VoxelRenderDataCount; index2++) {
			VoxelRenderStruct * first = render_data[index - 1];
			VoxelRenderStruct * second = render_data[index2];

			if (first->MaxBounds.Z > second->MaxBounds.Z) {
				render_data[index - 1] = second;
				render_data[index2] = first;
			}
		}
	}

	for (index = 0; ok && index < VoxelRenderDataCount; index++) {
		ok = Prepare_Gpu_Section(*render_data[index], center, out.Sections[index]);
	}

	int const width = MaxVoxelBounds.X - MinVoxelBounds.X;
	int const height = MaxVoxelBounds.Y - MinVoxelBounds.Y;
	out.PointX = (int)center.X - (width + 8) / 2;
	out.PointY = (int)center.Y - (height + 8) / 2;
	out.Width = width + 8;
	out.Height = height + 8;
	out.BoundsX = VOXEL_BITMAP_WIDTH / 2 - width / 2 - 4;
	out.BoundsY = VOXEL_BITMAP_HEIGHT / 2 - height / 2 - 4;
	out.Count = ok ? VoxelRenderDataCount : 0;

	/// As Count_Render: the per-section light is consumed by this render.
	_ViewLightValid = false;
	return(ok);
}


/// <summary>
/// Clears the entire voxel drawing buffer.
/// </summary>
void VoxelDrawSystem::Clear_Buffer(void)
{
	std::fill(std::begin(VoxelDrawBuffer), std::end(VoxelDrawBuffer), 0);
}


/// <summary>
/// Clears the entire voxel depth buffer.
/// </summary>
void VoxelDrawSystem::Clear_Z_Buffer(void)
{
	std::fill(std::begin(VoxelDrawZBuffer), std::end(VoxelDrawZBuffer), 0);
}


/*
 * True-colour voxel images for the GPU world view (voxtc.h). Nothing below runs unless the
 * view draws true-colour frames (VoxelTc::Enabled, set once a frame by the GPU sprite pass).
 */
namespace {

/// Shade code -> scale (3.13), fitted from the VPL rows (Fit_Scale_Table).
uint16_t _TcScale[256];
unsigned int _TcScaleSerial = 0;

/*
 * The compose surface (unit turret compositor): per pixel colour | code << 8 | the 8-bit pixel
 * the CPU should have composed there << 16 | composition stamp << 24.
 */
std::vector<uint32_t> _TcCompose;
std::vector<uint8_t> _TcComposeNormal;		// Per compose pixel: its voxel's view-space normal (NormalViewCode).
Surface const * _TcComposeSurface = nullptr;
int _TcComposeW = 0;
int _TcComposeH = 0;
uint32_t _TcComposeStamp = 1;


/// <summary>
/// Clips a same-size destination and source pair as Blit_Clip does (drect relative to the
/// window, against the window's size; srect against the source window's size).
/// </summary>
bool Tc_Clip_Pair(Rect & drect, Rect const & dwindow, Rect & srect, Rect const & swindow)
{
	if (drect.X < 0) {
		srect.X -= drect.X;
		srect.Width += drect.X;
		drect.Width += drect.X;
		drect.X = 0;
	}
	if (drect.Y < 0) {
		srect.Y -= drect.Y;
		srect.Height += drect.Y;
		drect.Height += drect.Y;
		drect.Y = 0;
	}
	int spill = (drect.X + drect.Width) - dwindow.Width;
	if (spill > 0) {
		srect.Width -= spill;
		drect.Width -= spill;
	}
	spill = (drect.Y + drect.Height) - dwindow.Height;
	if (spill > 0) {
		srect.Height -= spill;
		drect.Height -= spill;
	}
	if (srect.X < 0) {
		drect.X -= srect.X;
		srect.Width += srect.X;
		drect.Width += srect.X;
		srect.X = 0;
	}
	if (srect.Y < 0) {
		drect.Y -= srect.Y;
		srect.Height += srect.Y;
		drect.Height += srect.Y;
		srect.Y = 0;
	}
	spill = (srect.X + srect.Width) - swindow.Width;
	if (spill > 0) {
		srect.Width -= spill;
		drect.Width -= spill;
	}
	spill = (srect.Y + srect.Height) - swindow.Height;
	if (spill > 0) {
		srect.Height -= spill;
		drect.Height -= spill;
	}
	return drect.Width > 0 && drect.Height > 0 && srect.Width > 0 && srect.Height > 0;
}


/// <summary>
/// The plane's pixel at index if it describes the CPU's own 8-bit pixel there: the drawer
/// wrote VPL[row][colour], so a pixel whose 8-bit value is anything else (drawn later by
/// something without a plane, or never written) is refused. Returns 0 when refused.
/// </summary>
inline uint16_t Tc_Plane_Pixel(int index, unsigned char p8)
{
	unsigned int const v = VoxelTc::Plane[index];
	unsigned int const row1 = (v >> 16) & 0xFFu;
	unsigned int const colour = v & 0xFFu;
	if (row1 == 0 || row1 > MAX_PALETTE_LOOKUP_ENTRIES || colour == 0) {
		return 0;
	}
	if (VoxelPaletteTranslateTable[row1 - 1][colour] != p8) {
		return 0;
	}
	return uint16_t(v & 0xFFFFu);
}


/// <summary>
/// True-colour pixel of the voxel buffer at (x, y): the plane where it matches, else, for a
/// hole Fill_Voxel_Pinholes closed with the pixel above, that pixel's plane value, else the
/// CPU's own index at unit shade.
/// </summary>
uint16_t Tc_Resolve_Plane(int x, int y, uint8_t * normal = nullptr)
{
	int const index = y * VOXEL_BITMAP_WIDTH + x;
	unsigned char const p8 = VoxelDrawBuffer[index];
	if (normal != nullptr) {
		*normal = 0;
	}
	if (p8 == 0) {
		return 0;
	}
	uint16_t v = Tc_Plane_Pixel(index, p8);
	if (v != 0) {
		if (normal != nullptr) {
			*normal = uint8_t(VoxelTc::Plane[index] >> 24);	// Its voxel's view-space normal (NormalViewCode).
		}
		return v;
	}
	if (y > 0 && VoxelDrawBuffer[index - VOXEL_BITMAP_WIDTH] == p8) {
		v = Tc_Plane_Pixel(index - VOXEL_BITMAP_WIDTH, p8);
		if (v != 0) {
			if (normal != nullptr) {
				*normal = uint8_t(VoxelTc::Plane[index - VOXEL_BITMAP_WIDTH] >> 24);
			}
			return v;
		}
	}
	return uint16_t(p8 | (VoxelTc::SHADE_UNITY << 8));
}


/// <summary>
/// The compose store for dest, (re)made when the compose surface changes.
/// </summary>
uint32_t * Tc_Compose_Target(Surface const & dest)
{
	Rect const size = dest.Get_Rect();
	if (size.Width <= 0 || size.Height <= 0 || size.Width > 1024 || size.Height > 1024) {
		return nullptr;
	}
	if (_TcComposeSurface != &dest || _TcComposeW != size.Width || _TcComposeH != size.Height || _TcCompose.empty()) {
		_TcCompose.assign(size_t(size.Width) * size_t(size.Height), 0u);
		_TcComposeNormal.assign(size_t(size.Width) * size_t(size.Height), 0u);
		_TcComposeSurface = &dest;
		_TcComposeW = size.Width;
		_TcComposeH = size.Height;
	}
	return _TcCompose.data();
}


/// <summary>
/// Fits one scale per VPL row: the VPL is the palette times a row brightness, each result
/// matched back to the nearest palette entry (VoxelPaletteLibrary::Calculate_Lookup_Table).
/// The least-squares factor between every colour and its row entry recovers that brightness;
/// the scale between rows is interpolated linearly, so a code that falls on a row gives that
/// row's brightness and the steps in between are smooth.
/// </summary>
void Fit_Scale_Table(void)
{
	int const rows = (VPLLUTCount > 0 && VPLLUTCount <= MAX_PALETTE_LOOKUP_ENTRIES) ? VPLLUTCount : MAX_PALETTE_LOOKUP_ENTRIES;
	double scale[MAX_PALETTE_LOOKUP_ENTRIES];
	for (int row = 0; row < rows; row++) {
		double num = 0.0;
		double den = 0.0;
		for (int colour = 1; colour < VOXEL_PALETTE_SIZE; colour++) {
			RGBStruct const & p = VoxelRGBColors[colour];
			RGBStruct const & q = VoxelRGBColors[VoxelPaletteTranslateTable[row][colour]];
			num += double(p.Red) * q.Red + double(p.Green) * q.Green + double(p.Blue) * q.Blue;
			den += double(p.Red) * p.Red + double(p.Green) * p.Green + double(p.Blue) * p.Blue;
		}
		scale[row] = (den > 0.0) ? (num / den) : (double(row) / VOXEL_PALETTE_LOOKUP_NEUTRAL);
	}
	for (int code = 0; code < VoxelTc::SHADE_UNITY; code++) {
		double const f = double(code) / VoxelTc::SHADE_STEPS;
		int const i0 = std::min(int(f), rows - 1);
		int const i1 = std::min(i0 + 1, rows - 1);
		double const t = (i1 > i0) ? (f - i0) : 0.0;
		double const s = scale[i0] + (scale[i1] - scale[i0]) * t;
		_TcScale[code] = uint16_t(std::clamp<long>(std::lround(s * VoxelTc::SHADE_ONE), 0L, 65535L));
	}
	_TcScale[VoxelTc::SHADE_UNITY] = uint16_t(VoxelTc::SHADE_ONE);
}

}


void VoxelTc::Set_Wanted(bool planes, bool keep_caches)
{
	Enabled = planes;
	if (!planes) {
		Valid = false;
	}
	if (!keep_caches && (!_TcCompose.empty() || VoxelTcCache.Used() > 0)) {
		std::vector<uint32_t>().swap(_TcCompose);
		std::vector<uint8_t>().swap(_TcComposeNormal);
		_TcComposeSurface = nullptr;
		_TcComposeW = 0;
		_TcComposeH = 0;
		VoxelTcCache.Clear();
	}
}


void VoxelTc::Clear_Plane(void)
{
	if (DirtyLow <= DirtyHigh) {
		unsigned int const end = std::min<unsigned int>(DirtyHigh, VOXEL_BITMAP_WIDTH * VOXEL_BITMAP_HEIGHT + 1);
		std::memset(&Plane[DirtyLow], 0, size_t(end - DirtyLow + 1) * sizeof(Plane[0]));
	}
	DirtyLow = UINT_MAX;
	DirtyHigh = 0;
}


bool VoxelTc::Build_Image(Surface const & source, Rect const & rect, uint16_t * out, uint8_t * normals)
{
	if (out == nullptr || rect.Width <= 0 || rect.Height <= 0 || rect.X < 0 || rect.Y < 0) {
		return false;
	}

	if (&source == &VoxelSurface) {
		if (!Valid || rect.X + rect.Width > VOXEL_BITMAP_WIDTH || rect.Y + rect.Height > VOXEL_BITMAP_HEIGHT) {
			return false;
		}
		for (int y = 0; y < rect.Height; y++) {
			for (int x = 0; x < rect.Width; x++) {
				size_t const i = size_t(y) * size_t(rect.Width) + size_t(x);
				out[i] = Tc_Resolve_Plane(rect.X + x, rect.Y + y, (normals != nullptr) ? &normals[i] : nullptr);
			}
		}
		return true;
	}

	if (&source == _TcComposeSurface && !_TcCompose.empty()) {
		if (rect.X + rect.Width > _TcComposeW || rect.Y + rect.Height > _TcComposeH || source.Bytes_Per_Pixel() != 1) {
			return false;
		}
		unsigned char const * pixels = static_cast<unsigned char const *>(source.Lock(Point2D(rect.X, rect.Y)));
		if (pixels == nullptr) {
			return false;
		}
		int const stride = source.Stride();
		for (int y = 0; y < rect.Height; y++) {
			size_t const kept_at = size_t(rect.Y + y) * size_t(_TcComposeW) + size_t(rect.X);
			uint32_t const * kept = &_TcCompose[kept_at];
			uint8_t const * kept_n = (_TcComposeNormal.size() == _TcCompose.size()) ? &_TcComposeNormal[kept_at] : nullptr;
			unsigned char const * line = pixels + size_t(y) * size_t(stride);
			uint16_t * dst = out + size_t(y) * size_t(rect.Width);
			uint8_t * dst_n = (normals != nullptr) ? normals + size_t(y) * size_t(rect.Width) : nullptr;
			for (int x = 0; x < rect.Width; x++) {
				unsigned char const p8 = line[x];
				uint32_t const v = kept[x];
				uint8_t n = 0;
				if (p8 == 0) {
					dst[x] = 0;
				} else if ((v >> 24) == _TcComposeStamp && ((v >> 16) & 0xFFu) == p8 && (v & 0xFFu) != 0) {
					dst[x] = uint16_t(v & 0xFFFFu);
					n = (kept_n != nullptr) ? kept_n[x] : 0;
				} else {
					dst[x] = uint16_t(p8 | (SHADE_UNITY << 8));
				}
				if (dst_n != nullptr) {
					dst_n[x] = n;
				}
			}
		}
		source.Unlock();
		return true;
	}
	return false;
}


void VoxelTc::Begin_Compose(void)
{
	if (Enabled) {
		_TcComposeStamp = (_TcComposeStamp % 255u) + 1u;
	}
}


void VoxelTc::Composite_Plane(Surface const & dest, unsigned char const * xlat, Rect const & window, Rect const & drect, Rect const & srect)
{
	if (!Valid) {
		return;
	}
	Rect d = drect;
	Rect s = srect;
	if (!Tc_Clip_Pair(d, window, s, Rect(0, 0, VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT))) {
		return;
	}
	uint32_t * const target = Tc_Compose_Target(dest);
	if (target == nullptr) {
		return;
	}
	uint32_t const stamp = _TcComposeStamp << 24;
	for (int y = 0; y < d.Height; y++) {
		int const dy = window.Y + d.Y + y;
		int const sy = s.Y + y;
		if (dy < 0 || dy >= _TcComposeH) {
			continue;
		}
		for (int x = 0; x < d.Width; x++) {
			int const dx = window.X + d.X + x;
			int const sx = s.X + x;
			unsigned char const p8 = VoxelDrawBuffer[sy * VOXEL_BITMAP_WIDTH + sx];
			if (p8 == 0 || dx < 0 || dx >= _TcComposeW) {
				continue;
			}
			uint32_t const expected = (xlat != nullptr) ? xlat[p8] : p8;
			size_t const ti = size_t(dy) * size_t(_TcComposeW) + size_t(dx);
			uint8_t n = 0;
			target[ti] = uint32_t(Tc_Resolve_Plane(sx, sy, &n)) | (expected << 16) | stamp;
			if (ti < _TcComposeNormal.size()) {
				_TcComposeNormal[ti] = n;
			}
		}
	}
}


void VoxelTc::Composite_Image(Surface const & dest, unsigned char const * xlat, Rect const & window, Rect const & drect, uint16_t const * tc, unsigned char const * pixels8, int w, int h, uint8_t const * normals)
{
	if (tc == nullptr || pixels8 == nullptr || w <= 0 || h <= 0) {
		return;
	}
	Rect d = drect;
	Rect s(0, 0, w, h);
	if (!Tc_Clip_Pair(d, window, s, Rect(0, 0, w, h))) {
		return;
	}
	uint32_t * const target = Tc_Compose_Target(dest);
	if (target == nullptr) {
		return;
	}
	uint32_t const stamp = _TcComposeStamp << 24;
	for (int y = 0; y < d.Height; y++) {
		int const dy = window.Y + d.Y + y;
		int const sy = s.Y + y;
		if (dy < 0 || dy >= _TcComposeH) {
			continue;
		}
		for (int x = 0; x < d.Width; x++) {
			int const dx = window.X + d.X + x;
			size_t const si = size_t(sy) * size_t(w) + size_t(s.X + x);
			unsigned char const p8 = pixels8[si];
			if (p8 == 0 || dx < 0 || dx >= _TcComposeW) {
				continue;
			}
			uint32_t v = tc[si];
			uint8_t n = (normals != nullptr) ? normals[si] : 0;
			if (v == 0) {
				v = uint32_t(p8) | (uint32_t(SHADE_UNITY) << 8);
				n = 0;
			}
			uint32_t const expected = (xlat != nullptr) ? xlat[p8] : p8;
			size_t const ti = size_t(dy) * size_t(_TcComposeW) + size_t(dx);
			target[ti] = v | (expected << 16) | stamp;
			if (ti < _TcComposeNormal.size()) {
				_TcComposeNormal[ti] = n;
			}
		}
	}
}


void VoxelTc::View_Up(float & y, float & z)
{
	Vector3 const s = Get_Isometric_View_Matrix().Rotate_Vector(Vector3(0, 0, 1));
	float const l = std::sqrt(s.Y * s.Y + s.Z * s.Z);
	if (l < 1.0e-6f) {
		y = 0.866f;
		z = 0.5f;
		return;
	}
	y = s.Y / l;
	z = std::fabs(s.Z) / l;
}


uint16_t const * VoxelTc::Scale_Table(void)
{
	if (_TcScaleSerial != PaletteSerial) {
		Fit_Scale_Table();
		_TcScaleSerial = PaletteSerial;
	}
	return _TcScale;
}


void VoxelTc::Decode_Rle(unsigned char const * data, int w, int h, unsigned char * out)
{
	std::memset(out, 0, size_t(w) * size_t(h));
	unsigned char const * line = data;
	for (int y = 0; y < h; y++) {
		unsigned short len = 0;
		std::memcpy(&len, line, sizeof(len));
		if (len < 2) {
			break;
		}
		unsigned char const * p = line + 2;
		unsigned char const * const end = line + len;
		unsigned char * const row = out + size_t(y) * size_t(w);
		int x = 0;
		while (p < end && x < w) {
			unsigned char const value = *p++;
			if (value == 0) {
				if (p >= end) {
					break;
				}
				x += *p++;
			} else {
				row[x++] = value;
			}
		}
		line += len;
	}
}


uint64_t VoxelTc::Key(void const * cache, int key, void const * entry, unsigned int generation)
{
	uint64_t h = 0x9E3779B97F4A7C15ull ^ uint64_t(PaletteSerial);
	uint64_t const parts[4] = { uint64_t(reinterpret_cast<uintptr_t>(cache)), uint64_t(uint32_t(key)), uint64_t(reinterpret_cast<uintptr_t>(entry)), uint64_t(generation) };
	for (uint64_t part : parts) {
		h ^= part + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
		h *= 0xBF58476D1CE4E5B9ull;
		h ^= h >> 31;
	}
	return (h == 0) ? 1 : h;
}
