/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Structures at their art's own detail while the camera zoom magnifies the battlefield ([Video] ZoomDetail).
//
// The world is drawn once, one texel per game pixel, and the zoom magnifies the finished picture. A true-colour file at
// 2x or 4x is therefore reduced for that picture (tc32/tc_registry.cpp). While the view is magnified this pass draws the
// same sprites once more over the magnified battlefield from the file's own texels:
//
//  - The sprite pass writes a mask beside its colour (fs_gpusprite.sc): per game pixel which of these sprites is still
//    seen there and how much of it. What was drawn in front, opaque or thin, has lowered it.
//  - fs_zoomdetail.sc compares the reduced art with the finished scene around each pixel, reads off what light, weather,
//    fog and smoke did to it, and does the same to the full art. Nothing is lit or graded a second time.
//
// Only frames with such sprites in a magnified view have the mask; every other frame is drawn as before.

#include "zoomdetail.h"

#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "gputerrain.h"
#include "memstats.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "transientbuf.h"
#include "zoomdetailmath.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <unordered_map>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxil/fs_zoomdetail.sc.bin.h>) && __has_include(<dxil/fs_zoommask.sc.bin.h>)
#include <dxbc/vs_shroud.sc.bin.h>
#include <dxil/vs_shroud.sc.bin.h>
#include <spirv/vs_shroud.sc.bin.h>
#include <dxbc/fs_zoomdetail.sc.bin.h>
#include <dxil/fs_zoomdetail.sc.bin.h>
#include <spirv/fs_zoomdetail.sc.bin.h>
#include <dxbc/fs_zoommask.sc.bin.h>
#include <dxil/fs_zoommask.sc.bin.h>
#include <spirv/fs_zoommask.sc.bin.h>
#define OPENTS_ZOOM_DETAIL_SHADERS 1
#else
#define OPENTS_ZOOM_DETAIL_SHADERS 0
#endif

namespace {

size_t const UPLOAD_BUDGET = 1536u * 1024u;	// Bytes of art a frame may send; the rest keeps the 1x look until its turn.
static std::unordered_map<uint64_t, bool> _SolidCache;
int const IDLE_FRAMES = 3600;						// Frames without a magnified view before the textures go.
int const CROWDED_WAIT = 120;						// Frames between two times a block in use is emptied, when all of them are.
int const UNDER_REACH = 64;							// Sprites back that the structure under an overlay is looked for.
int const SAMPLERS = 9;
int const UNIFORM_ROWS = 18;

struct PageEntry
{
	int X = 0, Y = 0, W = 0, H = 0;					// Without the clear border.
	int Level = 0;
	int Block = 0;
	bool Solid = false;								// A fair part of the reduced image is opaque.
};

struct ListEntry
{
	ZoomDetailSprite Sprite;
	PageEntry Art;
	int Number = 0;
	int W = 0, H = 0;								// The reduced image.
	PageEntry NextArt;								// Of the frame it turns into,
	float NextShare = 0.0f;							// and how far the full image has: 0 while that frame is not on the page.
	bool HasOver = false;							// A second frame of the same file over it: the mark on a garrison's banner.
	ZoomDetailSprite Over;
	PageEntry OverArt;
	bool Overlay = false;							// Drawn as one picture with the structure it lies on.
	int Under = -1;									// That structure in the list, -1 none.
};

struct PageBlock
{
	GpuShelfPacker Packer;
	int X = 0, Y = 0;
	int Texels = 0;									// Used by this frame's sprites, and by the last one's.
	int LastTexels = 0;
};

struct Vertex
{
	float X, Y, U, V;
	uint32_t Colour;
};

bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ClearProgram = BGFX_INVALID_HANDLE;
bgfx::VertexLayout _Layout;
bgfx::UniformHandle _Uniform = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Samplers[SAMPLERS] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::TextureHandle _Art = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _ArtAux = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _Mask = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _Fb = BGFX_INVALID_HANDLE;
uint16_t _FbColor = bgfx::kInvalidHandle;
uint16_t _FbDepth = bgfx::kInvalidHandle;
int _MaskW = 0;
int _MaskH = 0;
int _PageW = 0;
int _PageH = 0;

std::vector<PageBlock> _Blocks;
std::vector<int> _BlockUsed;						// The frame each block was last used in.
std::unordered_map<uint64_t, PageEntry> _Page;
int _Tick = 2;
int _SinceCrowded = CROWDED_WAIT;
bool _Crowded = false;								// Art found no room though every block is in use.
int _Idle = 0;
size_t _Sent = 0;
bool _Failed = false;

bool _ViewOn = false;
bool _Gliding = false;
float _Zoom = 1.0f;
float _ViewX = 0.0f, _ViewY = 0.0f, _ViewW = 0.0f, _ViewH = 0.0f;

std::vector<ListEntry> _List;
ZoomDetailSource _Source;
bool _SourceSet = false;
bool _MaskBound = false;
bool _Debug = false;
int _DebugEvery = 0;
bool _DebugSmallPage = false;


void Destroy_Target(void)
{
	if (bgfx::isValid(_Fb)) bgfx::destroy(_Fb);
	if (bgfx::isValid(_Mask)) bgfx::destroy(_Mask);
	_Fb = BGFX_INVALID_HANDLE;
	_Mask = BGFX_INVALID_HANDLE;
	_FbColor = bgfx::kInvalidHandle;
	_FbDepth = bgfx::kInvalidHandle;
	_MaskW = 0;
	_MaskH = 0;
}


void Destroy_Page(void)
{
	if (bgfx::isValid(_Art)) bgfx::destroy(_Art);
	if (bgfx::isValid(_ArtAux)) bgfx::destroy(_ArtAux);
	_Art = BGFX_INVALID_HANDLE;
	_ArtAux = BGFX_INVALID_HANDLE;
	_Page.clear();
	_Blocks.clear();
	_BlockUsed.clear();
	_Crowded = false;
}


/// Empties one block of the page; its sprites go back to the 1x look until they are placed again.
void Empty_Block(int index)
{
	for (auto it = _Page.begin(); it != _Page.end();) {
		it = (it->second.Block == index) ? _Page.erase(it) : std::next(it);
	}
	_Blocks[index].Packer.Reset();
	_Blocks[index].LastTexels = 0;
	_BlockUsed[index] = 0;
}


#if OPENTS_ZOOM_DETAIL_SHADERS
template<size_t A, size_t B, size_t C>
bgfx::ShaderHandle Load(uint8_t const (&dxbc)[A], uint8_t const (&dxil)[B], uint8_t const (&spv)[C])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: return(bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(A))));
		case bgfx::RendererType::Direct3D12: return(bgfx::createShader(bgfx::makeRef(dxil, uint32_t(B))));
		case bgfx::RendererType::Vulkan: return(bgfx::createShader(bgfx::makeRef(spv, uint32_t(C))));
		default: break;
	}
	return BGFX_INVALID_HANDLE;
}

bgfx::ProgramHandle Link(bgfx::ShaderHandle vertex, bgfx::ShaderHandle fragment)
{
	if (bgfx::isValid(vertex) && bgfx::isValid(fragment)) {
		return(bgfx::createProgram(vertex, fragment, true));
	}
	if (bgfx::isValid(vertex)) bgfx::destroy(vertex);
	if (bgfx::isValid(fragment)) bgfx::destroy(fragment);
	return BGFX_INVALID_HANDLE;
}
#endif


/// Makes the programs and the art page the first time a sprite wants them. False: the zoom keeps the 1x look.
bool Ensure(void)
{
	if (_Failed) {
		return(false);
	}
	if (bgfx::isValid(_Art) && bgfx::isValid(_ArtAux) && bgfx::isValid(_Program) && bgfx::isValid(_ClearProgram)) {
		return(true);
	}
	if (_Gliding) {
		return(false);
	}
#if OPENTS_ZOOM_DETAIL_SHADERS
	bgfx::Caps const * caps = bgfx::getCaps();
	if (caps->originBottomLeft || caps->limits.maxFBAttachments < 2 || (caps->formats[bgfx::TextureFormat::RGBA16] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) == 0
		|| (caps->supported & BGFX_CAPS_BLEND_INDEPENDENT) == 0) {
		_Failed = true;
		return(false);
	}
	if (!bgfx::isValid(_Program)) {
		_Program = Link(Load(vs_shroud_dxbc, vs_shroud_dxil, vs_shroud_spv), Load(fs_zoomdetail_dxbc, fs_zoomdetail_dxil, fs_zoomdetail_spv));
	}
	if (!bgfx::isValid(_ClearProgram)) {
		_ClearProgram = Link(Load(vs_shroud_dxbc, vs_shroud_dxil, vs_shroud_spv), Load(fs_zoommask_dxbc, fs_zoommask_dxil, fs_zoommask_spv));
	}
	if (!bgfx::isValid(_Uniform)) {
		char const * const names[SAMPLERS] = { "s_tex", "s_zdMask", "s_tcAtlas", "s_tcAux", "s_zdArt", "s_zdAux", "s_tcLight", "s_lightRt", "s_bandRemap" };
		for (int i = 0; i < SAMPLERS; i++) {
			_Samplers[i] = bgfx::createUniform(names[i], bgfx::UniformType::Sampler);
		}
		_Uniform = bgfx::createUniform("u_zd", bgfx::UniformType::Vec4, UNIFORM_ROWS);
		_Layout.begin()
			.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
			.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
			.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
			.end();
	}
	if (!bgfx::isValid(_Art)) {
		bgfx::Stats const * stats = bgfx::getStats();
		int64_t free_mb = -1;
		int64_t const eff_max = (stats != nullptr) ? MemStats::Effective_Card_Budget_Signed(stats->gpuMemoryMax) : 0;
		if (stats != nullptr && eff_max > 0 && stats->gpuMemoryUsed >= 0) {
			free_mb = std::max<int64_t>(0, eff_max - stats->gpuMemoryUsed) / (1024 * 1024);
		}
		ZoomDetailMath::Page_Size(free_mb, int(caps->limits.maxTextureSize), _PageW, _PageH);
		if (_DebugSmallPage && _PageW > 0) {
			_PageW = ZoomDetailMath::BLOCK;
			_PageH = ZoomDetailMath::BLOCK / 2;
		}
		if (_PageW > 0) {
			uint64_t const flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			_Art = bgfx::createTexture2D(uint16_t(_PageW), uint16_t(_PageH), false, 1, bgfx::TextureFormat::RGBA8, flags);
			_ArtAux = bgfx::createTexture2D(uint16_t(_PageW), uint16_t(_PageH), false, 1, bgfx::TextureFormat::RG8, flags);
			int const side = _DebugSmallPage ? ZoomDetailMath::BLOCK / 2 : ZoomDetailMath::BLOCK;
			for (int y = 0; y + side <= _PageH; y += side) {
				for (int x = 0; x + side <= _PageW; x += side) {
					PageBlock block;
					block.X = x;
					block.Y = y;
					block.Packer.Init(side, side, 0);
					_Blocks.push_back(block);
				}
			}
			_BlockUsed.assign(_Blocks.size(), 0);
		}
		DebugString("[ZOOMDETAIL] art page %dx%d, video memory free %d MB\n", _PageW, _PageH, int(free_mb));
	}
	if (bgfx::isValid(_Art) && bgfx::isValid(_ArtAux) && bgfx::isValid(_Program) && bgfx::isValid(_ClearProgram)) {
		return(true);
	}
#endif
	DebugString("[ZOOMDETAIL] not available: structures keep the 1x look in the camera zoom\n");
	Destroy_Page();
	_Failed = true;
	return(false);
}


uint64_t Page_Key(tc32::TcFrameRT const * frame, int level)
{
	return (uint64_t(reinterpret_cast<uintptr_t>(frame)) << 3) | uint64_t(level & 7);
}


bool Resident(uint64_t key, PageEntry & out)
{
	auto const found = _Page.find(key);
	if (found == _Page.end()) {
		return(false);
	}
	out = found->second;
	if (!_Gliding) {
		_BlockUsed[out.Block] = _Tick;
		_Blocks[out.Block].Texels += (out.W + 2) * (out.H + 2);
	}
	return(true);
}


bool Place(tc32::TcFrameRT const * frame, int level, PageEntry & out)
{
	uint64_t const key = Page_Key(frame, level);
	if (Resident(key, out)) {
		return(true);
	}
	if (_Gliding) {
		return(false);
	}
	int const w = frame->w * level;
	int const h = frame->h * level;
	size_t const texels = size_t(w + 2) * size_t(h + 2);
	// One frame larger than the whole budget still goes, alone.
	if ((_Sent > 0 && _Sent + texels * 6u > UPLOAD_BUDGET)) {
		return(false);
	}
	tc32::Tc32Frame const & file = *frame->source;
	if (file.rgba.size() != size_t(file.w) * size_t(file.h) * 4u) {
		return(false);
	}
	int x = 0;
	int y = 0;
	int block = -1;
	for (int i = 0; i < int(_Blocks.size()) && block < 0; i++) {
		if (_Blocks[i].Packer.Alloc(w + 2, h + 2, x, y)) {
			block = i;
		}
	}
	if (block < 0) {
		if (_Blocks.empty() || w + 2 > _Blocks[0].Packer.Width || h + 2 > _Blocks[0].Packer.Height) {
			return(false);
		}
		// Only a block that neither this frame nor the last one drew from: nothing on the screen loses its detail.
		block = ZoomDetailMath::Oldest_Block(_BlockUsed.data(), int(_BlockUsed.size()), _Tick - 1);
		if (block < 0) {
			_Crowded = true;
			return(false);
		}
		Empty_Block(block);
		_Blocks[block].Packer.Alloc(w + 2, h + 2, x, y);
	}
	_BlockUsed[block] = _Tick;
	_Blocks[block].Texels += int(texels);
	x += _Blocks[block].X;
	y += _Blocks[block].Y;
	bgfx::Memory const * rgba = bgfx::alloc(uint32_t(texels * 4u));
	bgfx::Memory const * aux = bgfx::alloc(uint32_t(texels * 2u));
	ZoomDetailMath::ArtSource source;
	source.Rgba = file.rgba.data();
	source.Accent = (file.accent.size() * 4u == file.rgba.size()) ? file.accent.data() : nullptr;
	source.Emissive = (file.emissive.size() * 4u == file.rgba.size()) ? file.emissive.data() : nullptr;
	source.Width = file.w;
	source.Height = file.h;
	source.X = frame->source_dx;
	source.Y = frame->source_dy;
	ZoomDetailMath::Reduce(source, frame->scale / level, w, h, rgba->data, aux->data);
	bgfx::updateTexture2D(_Art, 0, 0, uint16_t(x), uint16_t(y), uint16_t(w + 2), uint16_t(h + 2), rgba);
	bgfx::updateTexture2D(_ArtAux, 0, 0, uint16_t(x), uint16_t(y), uint16_t(w + 2), uint16_t(h + 2), aux);
	_Sent += texels * 6u;
	bool is_solid = false;
	uint64_t const solid_key = uint64_t(reinterpret_cast<uintptr_t>(frame));
	auto solid_it = _SolidCache.find(solid_key);
	if (solid_it != _SolidCache.end()) {
		is_solid = solid_it->second;
	} else {
		size_t solid = 0;
		size_t seen = 0;
		for (tc32::TcTexel const & texel : frame->texels) {
			seen += (texel.a > 0) ? 1u : 0u;
			solid += (texel.a > 242) ? 1u : 0u;
		}
		is_solid = (solid * 4u >= seen);
		_SolidCache.emplace(solid_key, is_solid);
	}
	out = { x + 1, y + 1, w, h, level, block, is_solid };
	_Page[key] = out;
	return(true);
}


/*
 * A sprite of the previous one's file, within it and in the same light, is one picture with it: it shares the number, and
 * the shader lays the two over each other. Alone, a thin mark would have nothing solid to read the light from.
 */
bool Joins(ListEntry const & entry, ZoomDetailSprite const & s)
{
	ZoomDetailSprite const & base = entry.Sprite;
	return(!entry.HasOver && s.Frame->file != nullptr && s.Frame->file == base.Frame->file && s.Frame != base.Frame
		&& s.X >= base.X && s.Y >= base.Y && s.X + s.Frame->w <= base.X + entry.W && s.Y + s.Frame->h <= base.Y + entry.H
		&& s.Lit == base.Lit && s.ShadeRow == base.ShadeRow && s.BandTable == base.BandTable && s.UnlitLevel == base.UnlitLevel
		&& s.LightRow == base.LightRow && s.DarkLamps == base.DarkLamps && std::equal(std::begin(s.Glow), std::end(s.Glow), base.Glow));
}


/*
 * A structure's animation or lights get the structure they stand on, which the shader draws with them; so does other art
 * with next to nothing solid. With nothing under it such art is an overlay too, so that what it lies on leaves its pixels alone.
 */
void Find_Under(ListEntry & entry)
{
	ZoomDetailSprite const & s = entry.Sprite;
	if (!s.BuildingAnim && entry.Art.Solid) {
		return;
	}
	int const count = int(_List.size());
	for (int i = count - 1; i >= std::max(count - UNDER_REACH, 0) && entry.Under < 0; i--) {
		ListEntry const & below = _List[i];
		if (below.Overlay || !ZoomDetailMath::Lies_On(s.X, s.Y, entry.W, entry.H, below.Sprite.X, below.Sprite.Y, below.W, below.H)) {
			continue;
		}
		// Two pictures at most: a banner's mark under an animation has no place in the draw.
		if (below.HasOver && s.X < below.Over.X + below.Over.Frame->w && below.Over.X < s.X + entry.W
			&& s.Y < below.Over.Y + below.Over.Frame->h && below.Over.Y < s.Y + entry.H) {
			continue;
		}
		entry.Under = i;
	}
	entry.Overlay = entry.Under >= 0 || !entry.Art.Solid;
}

}	// namespace


void ZoomDetail_Set_View(bool on, float zoom, float x, float y, float w, float h)
{
	_ViewOn = on && zoom > 1.0f && Tc32_Is_Shown() && Options.ZoomDetail;
	_Zoom = zoom;
	_ViewX = x;
	_ViewY = y;
	_ViewW = w;
	_ViewH = h;
}


void ZoomDetail_Set_Gliding(bool gliding)
{
	_Gliding = gliding;
}


void ZoomDetail_Set_Debug(bool paint, int every, bool small_page)
{
	_DebugSmallPage = small_page;
	_Debug = paint;
	_DebugEvery = std::max(every, 0);
}


void ZoomDetail_Begin(void)
{
	_List.clear();
	_Sent = 0;
	if (_ViewOn) {
		_Idle = 0;
		if (!_Gliding) {
			_Tick++;
			_SinceCrowded = std::min(_SinceCrowded + 1, CROWDED_WAIT);
			int least = -1;
			for (int i = 0; i < int(_Blocks.size()); i++) {
				_Blocks[i].LastTexels = _Blocks[i].Texels;
				_Blocks[i].Texels = 0;
				if (least < 0 || _Blocks[i].LastTexels < _Blocks[least].LastTexels) {
					least = i;
				}
			}
			// Every block holds something on the screen: the one that shows the least goes, and not often.
			if (_Crowded && _SinceCrowded >= CROWDED_WAIT && least >= 0) {
				DebugString("[ZOOMDETAIL] art page crowded: block %d emptied, %d of its texels in use\n", least, _Blocks[least].LastTexels);
				Empty_Block(least);
				_SinceCrowded = 0;
			}
			_Crowded = false;
		}
	} else if (!_Gliding && bgfx::isValid(_Art) && ++_Idle > IDLE_FRAMES) {
		Destroy_Target();
		Destroy_Page();
		_Idle = 0;
	}
}


int ZoomDetail_Add(ZoomDetailSprite const & sprite)
{
	if (_DebugEvery > 0 && ((Frame / _DebugEvery) & 1) == 0) {
		return(0);
	}
	tc32::TcFrameRT const * frame = sprite.Frame;
	if (!_ViewOn || frame == nullptr || frame->source == nullptr || frame->shadow || int(_List.size()) >= ZoomDetailMath::MAX_SPRITES) {
		return(0);
	}
	int const level = ZoomDetailMath::Level(_Zoom, frame->scale);
	if (level == 0) {
		return(0);
	}
	// The shown part is the last present's: a margin keeps what scrolls in covered.
	float const margin = 64.0f;
	if (float(sprite.ClipX1) < _ViewX - margin || float(sprite.ClipX0) > _ViewX + _ViewW + margin
		|| float(sprite.ClipY1) < _ViewY - margin || float(sprite.ClipY0) > _ViewY + _ViewH + margin || !Ensure()) {
		return(0);
	}
	if (!_List.empty() && Joins(_List.back(), sprite)) {
		ListEntry & base = _List.back();
		if (Place(frame, base.Art.Level, base.OverArt)) {
			base.Over = sprite;
			base.HasOver = true;
			return(base.Number + (base.Overlay ? ZoomDetailMath::OVERLAY : 0));
		}
		// A different resident scale needs its own mask number.
		if (!_Gliding) return(0);
	}
	ListEntry entry;
	if (!Place(frame, level, entry.Art)) {
		// Between two levels the old one stays until the new one is there.
		bool held = false;
		for (int other = 2; other <= frame->scale && !held; other++) {
			held = Resident(Page_Key(frame, other), entry.Art);
		}
		if (!held) {
			return(0);
		}
	}
	if (sprite.Next != nullptr && sprite.Next->source != nullptr && Place(sprite.Next, entry.Art.Level, entry.NextArt)
		&& entry.NextArt.W == entry.Art.W && entry.NextArt.H == entry.Art.H) {
		entry.NextShare = sprite.Share;
	}
	entry.Sprite = sprite;
	entry.W = frame->w;
	entry.H = frame->h;
	entry.Number = int(_List.size()) + 1;
	Find_Under(entry);
	_List.push_back(entry);
	return(entry.Number + (entry.Overlay ? ZoomDetailMath::OVERLAY : 0));
}


bool ZoomDetail_World_Target(uint16_t world_color, uint16_t world_depth, int width, int height, uint16_t * fb)
{
	_MaskBound = false;
	if (_List.empty() || width <= 0 || height <= 0) {
		return(false);
	}
	if (!bgfx::isValid(_Fb) || _FbColor != world_color || _FbDepth != world_depth || _MaskW != width || _MaskH != height) {
		Destroy_Target();
		_Mask = bgfx::createTexture2D(uint16_t(width), uint16_t(height), false, 1, bgfx::TextureFormat::RGBA16,
			BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (bgfx::isValid(_Mask)) {
			bgfx::TextureHandle const targets[3] = { { world_color }, _Mask, { world_depth } };
			_Fb = bgfx::createFrameBuffer(3, targets, false);
		}
		if (!bgfx::isValid(_Fb)) {
			Destroy_Target();
			_List.clear();
			_Failed = true;
			DebugString("[ZOOMDETAIL] no mask of %dx%d: structures keep the 1x look in the camera zoom\n", width, height);
			return(false);
		}
		_FbColor = world_color;
		_FbDepth = world_depth;
		_MaskW = width;
		_MaskH = height;
	}
	*fb = _Fb.idx;
	_MaskBound = true;
	return(true);
}


void ZoomDetail_Forget_Target(void)
{
	Destroy_Target();
	_SourceSet = false;
	_MaskBound = false;
}


void ZoomDetail_Forget_Art(void)
{
	_List.clear();
	_SolidCache.clear();
	for (int i = 0; i < int(_Blocks.size()); i++) {
		Empty_Block(i);
	}
}


void ZoomDetail_Clear_Mask(uint16_t view, int width, int height)
{
	if (!_MaskBound || TransientBuf::Avail_Vertices(6, _Layout) < 6) {
		return;
	}
	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _Layout);
	Vertex * v = reinterpret_cast<Vertex *>(buffer.data);
	float const w = float(width);
	float const h = float(height);
	v[0] = { 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFFu };
	v[1] = { w, 0.0f, 0.0f, 0.0f, 0xFFFFFFFFu };
	v[2] = { w, h, 0.0f, 0.0f, 0xFFFFFFFFu };
	v[3] = v[0];
	v[4] = v[2];
	v[5] = { 0.0f, h, 0.0f, 0.0f, 0xFFFFFFFFu };
	bgfx::setVertexBuffer(0, &buffer);
	// The colour target keeps what it holds; the mask takes the shader's black.
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_INDEPENDENT | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE),
		BGFX_STATE_BLEND_FUNC_RT_1(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ZERO));
	bgfx::submit(bgfx::ViewId(view), _ClearProgram);
}


bool ZoomDetail_Mask_Bound(void)
{
	return(_MaskBound);
}


void ZoomDetail_Set_Source(ZoomDetailSource const * source)
{
	_SourceSet = source != nullptr;
	if (_SourceSet) {
		_Source = *source;
	}
}


bool ZoomDetail_Ready(void)
{
	return(_SourceSet && _MaskBound && !_List.empty() && bgfx::isValid(_Program) && bgfx::isValid(_Art));
}


void ZoomDetail_Submit(uint16_t view, ZoomDetailPart part, uint16_t scene, int scene_w, int scene_h, float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h)
{
	if (!ZoomDetail_Ready() || scene_w <= 0 || scene_h <= 0 || !(zoom_x > 0.0f) || !(zoom_y > 0.0f)) {
		return;
	}
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureHandle const textures[SAMPLERS] = { { scene }, _Mask, { _Source.TcAtlas }, { _Source.TcAux }, _Art, _ArtAux, { _Source.TcLight }, { _Source.Light }, { _Source.Band } };
	// The shown part in tactical pixels.
	float const left = src_x - float(world_x);
	float const top = src_y - float(world_y);
	float const right = left + float(dst_w) / zoom_x;
	float const bottom = top + float(dst_h) / zoom_y;
	for (ListEntry const & entry : _List) {
		ZoomDetailSprite const & s = entry.Sprite;
		if ((s.BuildingAnim && entry.Under < 0) != (part == ZOOM_DETAIL_OVER_MODELS)) {
			continue;
		}
		float const x0 = std::max(float(s.ClipX0), left);
		float const y0 = std::max(float(s.ClipY0), top);
		float const x1 = std::min(float(s.ClipX1), right);
		float const y1 = std::min(float(s.ClipY1), bottom);
		if (x1 <= x0 || y1 <= y0) {
			continue;
		}
		if (TransientBuf::Avail_Vertices(6, _Layout) < 6) {
			return;
		}
		bgfx::TransientVertexBuffer buffer;
		bgfx::allocTransientVertexBuffer(&buffer, 6, _Layout);
		Vertex * v = reinterpret_cast<Vertex *>(buffer.data);
		auto const corner = [&](float x, float y) -> Vertex {
			return { float(dst_x) + (x - left) * zoom_x, float(dst_y) + (y - top) * zoom_y, x - float(s.X), y - float(s.Y), 0xFFFFFFFFu };
		};
		v[0] = corner(x0, y0);
		v[1] = corner(x1, y0);
		v[2] = corner(x1, y1);
		v[3] = v[0];
		v[4] = v[2];
		v[5] = corner(x0, y1);
		ListEntry const none;
		ListEntry const & under = (entry.Under >= 0) ? _List[entry.Under] : none;
		ZoomDetailSprite const & u = under.Sprite;
		float const params[UNIFORM_ROWS][4] = {
			{ float(s.PageX), float(s.PageY), float(entry.W), float(entry.H) },
			{ float(entry.Art.X), float(entry.Art.Y), float(entry.Art.W), float(entry.Art.H) },
			{ float(s.X), float(s.Y), float(entry.Art.Level), float(entry.Number) },
			{ s.Lit, s.ShadeRow, s.BandTable, s.UnlitLevel },
			{ s.LightRow, s.DarkLamps ? 1.0f : 0.0f, _Source.LightPass ? 1.0f : 0.0f, _Debug ? 1.0f : 0.0f },
			{ zoom_x, zoom_y, 1.0f / float(_Source.TactW), 1.0f / float(_Source.TactH) },
			{ float(world_x), float(world_y), 1.0f / float(scene_w), 1.0f / float(scene_h) },
			{ _Source.TcAtlasTexel, _Source.TcLightTexel, 1.0f / float(_PageW), 1.0f / float(_PageH) },
			{ _Source.BandTexel, entry.Overlay ? 1.0f : 0.0f, (s.Next != nullptr) ? s.Share : 0.0f, entry.NextShare },
			{ float(entry.Over.PageX), float(entry.Over.PageY), entry.HasOver ? float(entry.Over.Frame->w) : 0.0f, entry.HasOver ? float(entry.Over.Frame->h) : 0.0f },
			{ float(entry.OverArt.X), float(entry.OverArt.Y), float(entry.Over.X - s.X), float(entry.Over.Y - s.Y) },
			{ float(u.PageX), float(u.PageY), float(under.W), float(under.H) },
			{ float(under.Art.X), float(under.Art.Y), float(u.X - s.X), float(u.Y - s.Y) },
			{ u.Lit, u.ShadeRow, u.BandTable, u.UnlitLevel },
			{ u.LightRow, u.DarkLamps ? 1.0f : 0.0f, float(under.Art.Level), float(under.Number) },
			{ s.Glow[0], s.Glow[1], s.Glow[2], s.Glow[3] },
			{ u.Glow[0], u.Glow[1], u.Glow[2], u.Glow[3] },
			{ float(s.NextPageX), float(s.NextPageY), float(entry.NextArt.X), float(entry.NextArt.Y) }
		};
		bgfx::setUniform(_Uniform, params, UNIFORM_ROWS);
		for (int i = 0; i < SAMPLERS; i++) {
			bgfx::setTexture(uint8_t(i), _Samplers[i], textures[i], (i == 4 || i == 5) ? linear : point);
		}
		bgfx::setVertexBuffer(0, &buffer);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(bgfx::ViewId(view), _Program);
	}
}


void ZoomDetail_Release(void)
{
	Destroy_Target();
	Destroy_Page();
	_List.clear();
	_SolidCache.clear();
	_SourceSet = false;
	_MaskBound = false;
	_Gliding = false;
	bgfx::ProgramHandle * const programs[] = { &_Program, &_ClearProgram };
	for (bgfx::ProgramHandle * program : programs) {
		if (bgfx::isValid(*program)) bgfx::destroy(*program);
		*program = BGFX_INVALID_HANDLE;
	}
	for (bgfx::UniformHandle & sampler : _Samplers) {
		if (bgfx::isValid(sampler)) bgfx::destroy(sampler);
		sampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_Uniform)) bgfx::destroy(_Uniform);
	_Uniform = BGFX_INVALID_HANDLE;
	_Failed = false;
}
