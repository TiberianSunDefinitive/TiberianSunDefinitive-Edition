/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * GPU voxels (gpuvoxel.h, modernization/docs/gpu_voxels.md). Render-only.
 *
 * Frame flow:
 *   record time  Draw_Voxel inside an open job -> VoxelDrawSystem::Render_Gpu (corners, 8.8
 *                projection, shading tables; no voxel walk) -> GpuVoxel_Add_Component copies
 *                plain numbers (instance words, shade tables, scratch area).
 *   bake         GpuVoxel_Bake places each finished job's image in the reserved quadrant of the
 *                true-colour voxel page; the sprite records of the job point there.
 *   submit       GpuVoxel_Submit dispatches, in the object view before its draws:
 *                1 cs_voxkey    per section: walk keys, largest wins per scratch pixel
 *                2 cs_voxtexel  per section: the winner writes its texel
 *                3 cs_voxfill   per job: pinhole fill per render, composition, page write
 *                4 cs_voxclear  per render: scratch back to zero
 *                Passes 2 and 3 also carry each pixel's lift (voxdrsys.h VoxelGpuSection) into
 *                the depth page, for records that write per-pixel depth (GpuVoxel_Set_Depth).
 *                Between dependent passes the scratch buffers change between read and write
 *                access, so bgfx puts a resource transition (a full barrier) between them.
 * Nothing reads game data after the bake; section buffers whose library is freed are destroyed
 * only after the next submit.
 */

#include "always.h"

#include "gpuvoxel.h"
#include "frameprof.h"

#include "bgfxbackend.h"
#include "ccfile.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "hdvoxel.h"
#include "ramfile.h"
#include "rawfile.h"
#include "rect.h"
#include "voxdrsys.h"
#include "voxlib.h"
#include "voxtc.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include "dxbc/cs_voxkey.sc.bin.h"
#include "dxil/cs_voxkey.sc.bin.h"
#include "spirv/cs_voxkey.sc.bin.h"
#include "dxbc/cs_voxtexel.sc.bin.h"
#include "dxil/cs_voxtexel.sc.bin.h"
#include "spirv/cs_voxtexel.sc.bin.h"
#include "dxbc/cs_voxfill.sc.bin.h"
#include "dxil/cs_voxfill.sc.bin.h"
#include "spirv/cs_voxfill.sc.bin.h"
#include "dxbc/cs_voxclear.sc.bin.h"
#include "dxil/cs_voxclear.sc.bin.h"
#include "spirv/cs_voxclear.sc.bin.h"
#include "dxbc/cs_voxhikey.sc.bin.h"
#include "dxil/cs_voxhikey.sc.bin.h"
#include "spirv/cs_voxhikey.sc.bin.h"
#include "dxbc/cs_voxhitexel.sc.bin.h"
#include "dxil/cs_voxhitexel.sc.bin.h"
#include "spirv/cs_voxhitexel.sc.bin.h"
#include "dxbc/cs_voxhifill.sc.bin.h"
#include "dxil/cs_voxhifill.sc.bin.h"
#include "spirv/cs_voxhifill.sc.bin.h"
#include "dxbc/cs_voxhiclear.sc.bin.h"
#include "dxil/cs_voxhiclear.sc.bin.h"
#include "spirv/cs_voxhiclear.sc.bin.h"
#endif

extern void (*VoxelLibrary_Clear_Hook)(VoxelLibrary const * library);	// voxlib.cpp
extern VoxelLibrary * (*VoxelDraw_Resolve_Hook)(VoxelLibrary * library);	// voxdrsys.cpp

namespace {

int const SCRATCH_W = 2048;						// Scratch (keys and texels), one word per pixel each.
int const SCRATCH_H = 1024;
uint32_t const INST_WORDS = 16;					// Must match VOXGPU_INST_WORDS (voxgpu_common.sh).
uint32_t const COMP_WORDS = 8;
uint32_t const JOB_WORDS = 4;
uint32_t const MAX_SECTION_CELLS = 1u << 20;	// x size * y size * z size: the walk key has 20 bits.

/*
 * Smooth vehicles (gpuvoxel.h GpuVoxel_Job_Hi). The compute shaders take any scale up to 4, but fs_gpusprite.sc
 * averages a 2 x 2 block and ignores any other scale; at 2 the larger images
 * need about four times the 1x areas, so the scratch holds about half of the 1x scratch's renders and the
 * page about half of the 1x quadrant's images; what does not fit is drawn at 1x as before (counted).
 */
int const HI_SCALE = 2;
int const HI_SCRATCH_W = 2048;
int const HI_SCRATCH_H = 2048;
int const HI_PAGE_W = 4096;						// At most 4096 x 2048: a record carries its place as x + 4096 y in one float.
int const HI_PAGE_H = 2048;
uint32_t const HI_NONE = 0xFFFFFFFFu;			// Instance word 14 and component word 4: no larger image.

struct SectionKey
{
	VoxelLibrary const * Lib;
	int Layer;
	int Info;
	bool operator==(SectionKey const & o) const { return Lib == o.Lib && Layer == o.Layer && Info == o.Info; }
};

struct SectionKeyHash
{
	size_t operator()(SectionKey const & k) const
	{
		uint64_t h = uint64_t(reinterpret_cast<uintptr_t>(k.Lib)) * 0x9E3779B97F4A7C15ull;
		h ^= uint64_t(uint32_t(k.Layer)) * 0xBF58476D1CE4E5B9ull + uint64_t(uint32_t(k.Info));
		return size_t(h ^ (h >> 29));
	}
};

struct Section
{
	bgfx::IndexBufferHandle Buffer = BGFX_INVALID_HANDLE;
	uint32_t Voxels = 0;
	bool Ok = false;
};

struct Comp
{
	int Job = -1;
	int Rx = 0, Ry = 0, Rw = 0, Rh = 0;		// Region in the 256 x 256 draw buffer.
	int Sx = 0, Sy = 0;						// Scratch origin of the region less a one pixel border.
	int Px = 0, Py = 0;						// Top left in the job's source space.
	int FirstInst = 0, Insts = 0;
	int HiSx = -1, HiSy = -1;				// Origin of the larger area in the hi scratch, or none.
};

struct Inst
{
	uint32_t W[INST_WORDS];
	uint16_t Buffer;
	uint32_t Voxels;
};

struct Job
{
	int Root = -1;							// The job opened by GpuVoxel_Open_Job this one belongs to (itself for a root).
	bool HasClip = false;
	Rect Clip;
	bool Failed = false;
	bool Closed = false;
	bool Depth = false;						// Root only: its records write per-pixel depth (GpuVoxel_Set_Depth).
	int FirstComp = 0;
	int Comps = 0;
	Rect Image;
	bool Placed = false;
	int PageX = 0, PageY = 0;
	bool HiPlaced = false;					// Its larger image is on the hi page at (HiX, HiY).
	int HiX = 0, HiY = 0;
};

struct FrameData
{
	std::vector<Job> Jobs;
	std::vector<Comp> Comps;
	std::vector<Inst> Insts;
	std::vector<uint32_t> Tables;
	void Clear(void) { Jobs.clear(); Comps.clear(); Insts.clear(); Tables.clear(); }
};

struct Stats
{
	uint32_t Jobs = 0, Drawn = 0, Failed = 0, Unplaced = 0, NoScratch = 0, NoSection = 0;
	uint32_t Comps = 0, Insts = 0;
	uint64_t Voxels = 0;
	uint32_t Frames = 0;
	uint32_t HiDrawn = 0, HiNoScratch = 0, HiUnplaced = 0;
};

bool _Tried = false;
bool _Ready = false;
bool _NeedFullClear = false;					// The scratch has not been emptied yet (first submit does it).
bgfx::ProgramHandle _ProgKey = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgTexel = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgFill = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgClear = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Params = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _KeyBuf = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _TexelBuf = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _VplBuf = BGFX_INVALID_HANDLE;
unsigned int _VplSerial = 0;
// Per-pixel depth: the winning voxel's lift per scratch pixel, and per image pixel in an RGBA8 page
// the size of the GPU voxel quadrant. Without them every record keeps the stepped depth.
bgfx::DynamicIndexBufferHandle _LiftBuf = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _DepthPage = BGFX_INVALID_HANDLE;
int _DepthPageSize = 0;

struct Growing
{
	bgfx::DynamicIndexBufferHandle Handle = BGFX_INVALID_HANDLE;
	uint32_t Capacity = 0;
};
Growing _InstBuf, _TableBuf, _CompBuf, _JobBuf;

std::unordered_map<SectionKey, Section, SectionKeyHash> _Sections;
std::vector<bgfx::IndexBufferHandle> _DestroyAfterSubmit;
uint64_t _SectionBytes = 0;

FrameData _Cap;
FrameData _Baked;
bool _BakedPending = false;
int _CurrentJob = -1;
GpuShelfPacker _ScratchPack;
GpuShelfPacker _PagePack;
Stats _Stats;

// Smooth vehicles: made on first use with the option on, released when it is off.
bool _HiTried = false;
bool _HiReady = false;
bool _HiNeedFullClear = false;
bool _HiWanted = false;							// The option, in the Modern HD look, with GPU voxels ready.
bool _HiOn = false;								// This frame's capture takes larger areas.
bool _HiBaked = false;							// The baked frame has larger images to make.
bgfx::ProgramHandle _ProgHiKey = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgHiTexel = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgHiFill = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ProgHiClear = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _HiKeyBuf = BGFX_INVALID_HANDLE;
bgfx::DynamicIndexBufferHandle _HiTexelBuf = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _HiPage = BGFX_INVALID_HANDLE;
Growing _HiJobBuf;
GpuShelfPacker _HiScratchPack;
GpuShelfPacker _HiPagePack;


#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
bgfx::ShaderHandle Load_Compute(uint8_t const * dxbc, uint32_t dxbc_size, uint8_t const * dxil, uint32_t dxil_size, uint8_t const * spv, uint32_t spv_size)
{
	uint8_t const * data = nullptr;
	uint32_t size = 0;
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			data = dxbc;
			size = dxbc_size;
			break;
		case bgfx::RendererType::Direct3D12:
			data = dxil;
			size = dxil_size;
			break;
		case bgfx::RendererType::Vulkan:
			data = spv;
			size = spv_size;
			break;
		default:
			return BGFX_INVALID_HANDLE;
	}
	if (data == nullptr || size == 0) {
		return BGFX_INVALID_HANDLE;
	}
	return bgfx::createShader(bgfx::makeRef(data, size));
}


bgfx::ProgramHandle Make_Program(bgfx::ShaderHandle cs)
{
	if (!bgfx::isValid(cs)) {
		return BGFX_INVALID_HANDLE;
	}
	return bgfx::createProgram(cs, true);
}
#endif


struct HdVoxelSidecar
{
	bool Checked = false;
	std::unique_ptr<VoxelLibrary> Lib;
};
std::unordered_map<uintptr_t, HdVoxelSidecar> _HdVoxels;

static_assert(sizeof(VoxelHeaderStruct) == HdVoxel::HEADER_BYTES && sizeof(VoxelLayerHeaderStruct) == HdVoxel::LAYER_BYTES
	&& sizeof(VoxelLayerInfoStruct) == HdVoxel::INFO_BYTES, "the check of HD voxel files reads them as VoxelLibrary does");


// The HD model of a library from HD\Voxels; null when there is none, or it is damaged or not made of the same layers.
std::unique_ptr<VoxelLibrary> Load_Hd_Library(VoxelLibrary & lib)
{
	char path[96];
	std::snprintf(path, sizeof(path), "HD\\Voxels\\%s", lib.Get_Source_Name());
	RawFileClass loose(path);
	CCFileClass mixed(path);
	FileClass & file = loose.Is_Available() ? static_cast<FileClass &>(loose) : static_cast<FileClass &>(mixed);
	int const size = file.Is_Available() ? file.Size() : 0;
	if (size <= 0) {
		return nullptr;
	}
	std::vector<uint8_t> bytes;
	if (size_t(size) <= HdVoxel::FILE_BYTES_MAX) {
		bytes.resize(size_t(size));
		if (file.Read(bytes.data(), size) != size) {
			bytes.clear();
		}
	}
	std::unique_ptr<VoxelLibrary> hd;
	if (HdVoxel::File_Is_Sound(bytes.data(), bytes.size())) {
		RAMFileClass memory(bytes.data(), size);
		hd = std::make_unique<VoxelLibrary>(memory, false);
	}
	bool fits = hd != nullptr && !hd->Load_Failed() && hd->Get_Layer_Count() == lib.Get_Layer_Count()
		&& hd->Get_Layer_Info_Count() == lib.Get_Layer_Info_Count();
	for (unsigned int i = 0; fits && i < hd->Get_Layer_Count(); i++) {
		fits = hd->Get_Layer(int(i)).InfoIndex == lib.Get_Layer(int(i)).InfoIndex;
	}
	if (!fits) {
		DebugString("[GPUVOXEL] %s is damaged or does not fit the original model; not used\n", path);
		return nullptr;
	}
	return hd;
}


VoxelLibrary * Resolve_Hd_Library(VoxelLibrary * lib)
{
	if (lib == nullptr || !Options.HdArtwork || !GpuSprite_Skip_Cpu || Backend_Get_Visual_Mode() != VISUAL_MODE_MODERN_HD) {
		return lib;
	}
	char const * name = lib->Get_Source_Name();
	if (name == nullptr || name[0] == '\0') {
		return lib;
	}
	HdVoxelSidecar & entry = _HdVoxels[reinterpret_cast<uintptr_t>(lib)];
	if (!entry.Checked) {
		entry.Checked = true;
		entry.Lib = Load_Hd_Library(*lib);
	}
	return (entry.Lib != nullptr) ? entry.Lib.get() : lib;
}


void Forget_Library(VoxelLibrary const * library)
{
	auto const hit = _HdVoxels.find(reinterpret_cast<uintptr_t>(library));
	if (hit != _HdVoxels.end()) {
		std::unique_ptr<VoxelLibrary> owned = std::move(hit->second.Lib);
		_HdVoxels.erase(hit);
		owned.reset();
	}
	for (auto it = _Sections.begin(); it != _Sections.end();) {
		if (it->first.Lib == library) {
			if (bgfx::isValid(it->second.Buffer)) {
				_DestroyAfterSubmit.push_back(it->second.Buffer);
				_SectionBytes -= uint64_t(it->second.Voxels) * 8u;
			}
			it = _Sections.erase(it);
		} else {
			++it;
		}
	}
}


bool Init_Once(void)
{
	if (_Tried) {
		return _Ready;
	}
	_Tried = true;
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	bgfx::Caps const * caps = bgfx::getCaps();
	if (caps == nullptr || (caps->supported & BGFX_CAPS_COMPUTE) == 0
		|| (caps->formats[bgfx::TextureFormat::RGBA8] & BGFX_CAPS_FORMAT_TEXTURE_IMAGE_WRITE) == 0) {
		DebugString("[GPUVOXEL] not available: no compute or no RGBA8 image write; voxels stay on the CPU path\n");
		return false;
	}
	_ProgKey = Make_Program(Load_Compute(cs_voxkey_dxbc, sizeof(cs_voxkey_dxbc), cs_voxkey_dxil, sizeof(cs_voxkey_dxil), cs_voxkey_spv, sizeof(cs_voxkey_spv)));
	_ProgTexel = Make_Program(Load_Compute(cs_voxtexel_dxbc, sizeof(cs_voxtexel_dxbc), cs_voxtexel_dxil, sizeof(cs_voxtexel_dxil), cs_voxtexel_spv, sizeof(cs_voxtexel_spv)));
	_ProgFill = Make_Program(Load_Compute(cs_voxfill_dxbc, sizeof(cs_voxfill_dxbc), cs_voxfill_dxil, sizeof(cs_voxfill_dxil), cs_voxfill_spv, sizeof(cs_voxfill_spv)));
	_ProgClear = Make_Program(Load_Compute(cs_voxclear_dxbc, sizeof(cs_voxclear_dxbc), cs_voxclear_dxil, sizeof(cs_voxclear_dxil), cs_voxclear_spv, sizeof(cs_voxclear_spv)));
	_Params = bgfx::createUniform("u_voxParams", bgfx::UniformType::Vec4);
	uint32_t const cells = uint32_t(SCRATCH_W) * uint32_t(SCRATCH_H);
	uint16_t const rw = BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ_WRITE;
	_KeyBuf = bgfx::createDynamicIndexBuffer(cells, rw);
	_TexelBuf = bgfx::createDynamicIndexBuffer(cells, rw);
	_LiftBuf = bgfx::createDynamicIndexBuffer(cells, rw);
	_VplBuf = bgfx::createDynamicIndexBuffer(uint32_t(MAX_PALETTE_LOOKUP_ENTRIES * VOXEL_PALETTE_SIZE), BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ);
	if (!bgfx::isValid(_ProgKey) || !bgfx::isValid(_ProgTexel) || !bgfx::isValid(_ProgFill) || !bgfx::isValid(_ProgClear)
		|| !bgfx::isValid(_Params) || !bgfx::isValid(_KeyBuf) || !bgfx::isValid(_TexelBuf) || !bgfx::isValid(_LiftBuf) || !bgfx::isValid(_VplBuf)) {
		DebugString("[GPUVOXEL] not available: programs or buffers could not be made; voxels stay on the CPU path\n");
		GpuVoxel_Shutdown();
		_Tried = true;
		return false;
	}
	/*
	 * The scratch is emptied once by pass 4 over its whole area (a GPU-written buffer cannot be
	 * filled from the CPU); no object is drawn this way until that ran. Afterwards pass 4
	 * returns every area a frame used to zero.
	 */
	_NeedFullClear = true;
	_ScratchPack.Init(SCRATCH_W, SCRATCH_H, 0);
	VoxelLibrary_Clear_Hook = &Forget_Library;
	VoxelDraw_Resolve_Hook = &Resolve_Hd_Library;
	_Ready = true;
	DebugString("[GPUVOXEL] ready: scratch %d x %d (%u KB), compute voxel rendering on\n", SCRATCH_W, SCRATCH_H, unsigned(cells * 12u / 1024u));
#endif
	return _Ready;
}


void Release_Hi(void)
{
	auto const kill_prog = [](bgfx::ProgramHandle & h) { if (bgfx::isValid(h)) { bgfx::destroy(h); } h = BGFX_INVALID_HANDLE; };
	auto const kill_dib = [](bgfx::DynamicIndexBufferHandle & h) { if (bgfx::isValid(h)) { bgfx::destroy(h); } h = BGFX_INVALID_HANDLE; };
	kill_prog(_ProgHiKey);
	kill_prog(_ProgHiTexel);
	kill_prog(_ProgHiFill);
	kill_prog(_ProgHiClear);
	kill_dib(_HiKeyBuf);
	kill_dib(_HiTexelBuf);
	kill_dib(_HiJobBuf.Handle);
	_HiJobBuf.Capacity = 0;
	if (bgfx::isValid(_HiPage)) {
		bgfx::destroy(_HiPage);
	}
	_HiPage = BGFX_INVALID_HANDLE;
	_HiReady = false;
	_HiTried = false;
	_HiNeedFullClear = false;
	_HiOn = false;
	_HiBaked = false;
}


uint32_t Hi_Bytes(void)
{
	return _HiReady ? uint32_t(HI_SCRATCH_W) * uint32_t(HI_SCRATCH_H) * 8u + uint32_t(HI_PAGE_W) * uint32_t(HI_PAGE_H) * 4u : 0u;
}


bool Init_Hi_Once(void)
{
	if (_HiTried) {
		return _HiReady;
	}
	_HiTried = true;
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	_ProgHiKey = Make_Program(Load_Compute(cs_voxhikey_dxbc, sizeof(cs_voxhikey_dxbc), cs_voxhikey_dxil, sizeof(cs_voxhikey_dxil), cs_voxhikey_spv, sizeof(cs_voxhikey_spv)));
	_ProgHiTexel = Make_Program(Load_Compute(cs_voxhitexel_dxbc, sizeof(cs_voxhitexel_dxbc), cs_voxhitexel_dxil, sizeof(cs_voxhitexel_dxil), cs_voxhitexel_spv, sizeof(cs_voxhitexel_spv)));
	_ProgHiFill = Make_Program(Load_Compute(cs_voxhifill_dxbc, sizeof(cs_voxhifill_dxbc), cs_voxhifill_dxil, sizeof(cs_voxhifill_dxil), cs_voxhifill_spv, sizeof(cs_voxhifill_spv)));
	_ProgHiClear = Make_Program(Load_Compute(cs_voxhiclear_dxbc, sizeof(cs_voxhiclear_dxbc), cs_voxhiclear_dxil, sizeof(cs_voxhiclear_dxil), cs_voxhiclear_spv, sizeof(cs_voxhiclear_spv)));
	uint32_t const cells = uint32_t(HI_SCRATCH_W) * uint32_t(HI_SCRATCH_H);
	uint16_t const rw = BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ_WRITE;
	_HiKeyBuf = bgfx::createDynamicIndexBuffer(cells, rw);
	_HiTexelBuf = bgfx::createDynamicIndexBuffer(cells, rw);
	_HiPage = bgfx::createTexture2D(uint16_t(HI_PAGE_W), uint16_t(HI_PAGE_H), false, 1, bgfx::TextureFormat::RGBA8,
		BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_ProgHiKey) || !bgfx::isValid(_ProgHiTexel) || !bgfx::isValid(_ProgHiFill) || !bgfx::isValid(_ProgHiClear)
		|| !bgfx::isValid(_HiKeyBuf) || !bgfx::isValid(_HiTexelBuf) || !bgfx::isValid(_HiPage)) {
		DebugString("[GPUVOXEL] smooth vehicles not available: programs or buffers could not be made; voxel images stay at 1x\n");
		Release_Hi();
		_HiTried = true;
		return false;
	}
	_HiNeedFullClear = true;					// As the 1x scratch: emptied once by the clear pass before first use.
	_HiScratchPack.Init(HI_SCRATCH_W, HI_SCRATCH_H, 0);
	_HiReady = true;
	DebugString("[GPUVOXEL] smooth vehicles ready: scale %d, scratch %d x %d, page %d x %d (%u KB)\n",
		HI_SCALE, HI_SCRATCH_W, HI_SCRATCH_H, HI_PAGE_W, HI_PAGE_H, unsigned(Hi_Bytes() / 1024u));
#endif
	return _HiReady;
}


/// <summary>
/// The GPU copy of one section: per voxel its column, its z offset in the forward and in the
/// backward parse of the column (each exactly as the CPU drawers step it) and its index within
/// the column. Built once from the library's own span tables and data; a section whose two
/// parses disagree, or that does not fit the walk key, is refused (the object then stays on the
/// CPU path).
/// </summary>
Section const * Ensure_Section(VoxelLibrary * lib, int layer, int info)
{
	SectionKey const key{ lib, layer, info };
	auto const found = _Sections.find(key);
	if (found != _Sections.end()) {
		return found->second.Ok ? &found->second : nullptr;
	}
	Section & sec = _Sections[key];
	if (lib == nullptr || lib->Load_Failed()) {
		return nullptr;
	}
	VoxelLibrary::LayerInfoStruct const & li = lib->Get_Layer_Info(layer, info);
	uint32_t const xs = li.XSize;
	uint32_t const ys = li.YSize;
	uint32_t const zs = li.ZSize;
	if (xs == 0 || ys == 0 || zs == 0 || xs * ys * zs > MAX_SECTION_CELLS || li.NormalType == 0 || li.NormalType > 4
		|| li.StartOffset == nullptr || li.EndOffset == nullptr || li.DataOffset == nullptr) {
		return nullptr;
	}

	unsigned char const * const data_begin = li.DataOffset;
	std::vector<uint32_t> words;
	struct Fwd { uint32_t Z, Colour, Normal; };
	std::vector<Fwd> fwd;
	std::vector<uint32_t> rev_off;
	std::vector<uint32_t> rev_cn;	// colour | normal << 8 as met backwards

	for (uint32_t c = 0; c < xs * ys; c++) {
		uint32_t const so = reinterpret_cast<uint32_t const *>(li.StartOffset)[c];
		uint32_t const eo = reinterpret_cast<uint32_t const *>(li.EndOffset)[c];
		if (so == UINT_MAX) {
			continue;
		}
		if (eo == UINT_MAX) {
			return nullptr;
		}
		fwd.clear();
		rev_off.clear();
		rev_cn.clear();

		// Forward parse, as Draw_Voxel_Regular_Normals_Lighting.
		{
			unsigned char const * p = data_begin + so;
			uint32_t remaining = zs;
			uint32_t z = 0;
			int guard = 0;
			while (remaining) {
				if (++guard > 1024 || p < data_begin) {
					return nullptr;
				}
				uint32_t const delta = *p++;
				if (delta > remaining) {
					return nullptr;
				}
				z += delta;
				remaining -= delta;
				uint32_t run = *p++;
				if (run > remaining) {
					return nullptr;
				}
				remaining -= run;
				while (run) {
					uint32_t const colour = *p++;
					uint32_t const normal = *p++;
					fwd.push_back({ z, colour, normal });
					z++;
					run--;
				}
				p++;
			}
		}
		// Backward parse, as Draw_Voxel_Reverse_Normals_Lighting: offsets from the column start.
		{
			unsigned char const * p = data_begin + eo;
			uint32_t remaining = zs;
			uint32_t off = 0;
			int guard = 0;
			while (remaining) {
				if (++guard > 1024 || p < data_begin) {
					return nullptr;
				}
				uint32_t run = *p--;
				if (run > remaining) {
					return nullptr;
				}
				remaining -= run;
				while (run) {
					uint32_t const normal = *p--;
					uint32_t const colour = *p--;
					rev_off.push_back(off);
					rev_cn.push_back(colour | (normal << 8));
					off++;
					run--;
				}
				p--;
				uint32_t const delta = *p--;
				if (delta > remaining) {
					return nullptr;
				}
				off += delta;
				remaining -= delta;
			}
		}
		size_t const n = fwd.size();
		if (n != rev_off.size() || n > 255) {
			return nullptr;
		}
		uint32_t const vx = c % xs;
		uint32_t const vy = c / xs;
		for (size_t i = 0; i < n; i++) {
			size_t const j = n - 1 - i;		// The same voxel met backwards.
			if (rev_cn[j] != (fwd[i].Colour | (fwd[i].Normal << 8)) || fwd[i].Z > 255 || rev_off[j] > 255) {
				return nullptr;
			}
			words.push_back(vx | (vy << 8) | (fwd[i].Z << 16) | (rev_off[j] << 24));
			words.push_back(fwd[i].Colour | (fwd[i].Normal << 8) | (uint32_t(i) << 16) | (uint32_t(n) << 24));
		}
	}
	if (words.empty()) {
		return nullptr;
	}
	sec.Buffer = bgfx::createIndexBuffer(bgfx::copy(words.data(), uint32_t(words.size() * 4u)), BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ);
	if (!bgfx::isValid(sec.Buffer)) {
		return nullptr;
	}
	sec.Voxels = uint32_t(words.size() / 2u);
	sec.Ok = true;
	_SectionBytes += uint64_t(sec.Voxels) * 8u;
	return &sec;
}


// A failure anywhere fails the whole object (its root job and every image of it).
void Fail_Job(int job)
{
	if (job >= 0 && job < int(_Cap.Jobs.size())) {
		int const root = _Cap.Jobs[size_t(job)].Root;
		_Cap.Jobs[size_t((root >= 0) ? root : job)].Failed = true;
	}
}


bool Job_Failed(FrameData const & data, int job)
{
	Job const & j = data.Jobs[size_t(job)];
	int const root = (j.Root >= 0) ? j.Root : job;
	return data.Jobs[size_t(root)].Failed;
}


bool Ensure_Growing(Growing & g, uint32_t words, uint16_t flags)
{
	if (bgfx::isValid(g.Handle) && g.Capacity >= words) {
		return true;
	}
	if (bgfx::isValid(g.Handle)) {
		bgfx::destroy(g.Handle);
	}
	uint32_t cap = std::max<uint32_t>(4096u, g.Capacity);
	while (cap < words) {
		cap *= 2u;
	}
	g.Handle = bgfx::createDynamicIndexBuffer(cap, flags);
	g.Capacity = bgfx::isValid(g.Handle) ? cap : 0u;
	return bgfx::isValid(g.Handle);
}


bool Upload(Growing & g, std::vector<uint32_t> const & words)
{
	if (words.empty()) {
		return true;
	}
	if (!Ensure_Growing(g, uint32_t(words.size()), BGFX_BUFFER_INDEX32 | BGFX_BUFFER_COMPUTE_READ)) {
		return false;
	}
	bgfx::update(g.Handle, 0, bgfx::copy(words.data(), uint32_t(words.size() * 4u)));
	return true;
}


// RGBA8 like the voxel page, so it needs no image format support beyond what the page has.
bool Ensure_Depth_Page(int size)
{
	if (bgfx::isValid(_DepthPage) && _DepthPageSize == size) {
		return true;
	}
	if (bgfx::isValid(_DepthPage)) {
		bgfx::destroy(_DepthPage);
	}
	_DepthPageSize = 0;
	_DepthPage = bgfx::createTexture2D(uint16_t(size), uint16_t(size), false, 1, bgfx::TextureFormat::RGBA8,
		BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_DepthPage)) {
		return false;
	}
	_DepthPageSize = size;
	return true;
}

}	// namespace


bool GpuVoxel_Available(void)
{
	if (!GpuSprite_Skip_Cpu || !VoxelTc::Wanted()) {
		return false;
	}
	if (!Init_Once() || _NeedFullClear) {
		return false;
	}
	int size = 0;
	return GpuSprite_Gpu_Voxel_Page(nullptr, nullptr, nullptr, &size) && Ensure_Depth_Page(size);
}


int GpuVoxel_Open_Job(Rect const * clip)
{
	if (_CurrentJob >= 0 || !_Ready) {
		return -1;
	}
	Job job;
	job.Root = int(_Cap.Jobs.size());
	job.HasClip = clip != nullptr;
	if (clip != nullptr) {
		job.Clip = *clip;
	}
	job.FirstComp = int(_Cap.Comps.size());
	_Cap.Jobs.push_back(job);
	_CurrentJob = int(_Cap.Jobs.size()) - 1;
	_Stats.Jobs++;
	return _CurrentJob;
}


int GpuVoxel_Sub_Job(void)
{
	if (_CurrentJob < 0) {
		return -1;
	}
	Job job;
	job.Root = _CurrentJob;
	job.FirstComp = int(_Cap.Comps.size());
	_Cap.Jobs.push_back(job);
	return int(_Cap.Jobs.size()) - 1;
}


bool GpuVoxel_Close_Job(int job)
{
	if (job < 0 || job >= int(_Cap.Jobs.size())) {
		return false;
	}
	if (_CurrentJob == job) {
		_CurrentJob = -1;
	}
	// The root and the images opened under it are finished; an object with no image at all fails.
	int comps = 0;
	for (size_t i = size_t(job); i < _Cap.Jobs.size(); i++) {
		Job & j = _Cap.Jobs[i];
		if (j.Root == job) {
			j.Closed = true;
			comps += j.Comps;
		}
	}
	Job & root = _Cap.Jobs[size_t(job)];
	if (comps == 0) {
		root.Failed = true;
	}
	if (root.Failed) {
		_Stats.Failed++;
	}
	return !root.Failed;
}


int GpuVoxel_Capture_Job(void)
{
	return _CurrentJob;
}


void GpuVoxel_Capture_Fail(void)
{
	Fail_Job(_CurrentJob);
}


void GpuVoxel_Set_Depth(int job, bool on)
{
	if (job >= 0 && job < int(_Cap.Jobs.size())) {
		int const root = _Cap.Jobs[size_t(job)].Root;
		_Cap.Jobs[size_t((root >= 0) ? root : job)].Depth = on;
	}
}


bool GpuVoxel_Job_Depth(int job)
{
	if (job < 0 || job >= int(_Cap.Jobs.size()) || !bgfx::isValid(_DepthPage)) {
		return false;
	}
	int const root = _Cap.Jobs[size_t(job)].Root;
	return _Cap.Jobs[size_t((root >= 0) ? root : job)].Depth;
}


bool GpuVoxel_Depth_Page(uint16_t * tex_idx, int * size)
{
	if (!_Ready || !bgfx::isValid(_DepthPage)) {
		return false;
	}
	if (tex_idx != nullptr) *tex_idx = _DepthPage.idx;
	if (size != nullptr) *size = _DepthPageSize;
	return true;
}


bool GpuVoxel_Add_Component(int job, VoxelGpuRender const & render, int x, int y)
{
	FrameProf::Scope prof_add(FrameProf::S_Voxel_Add);
	if (job < 0 || job >= int(_Cap.Jobs.size()) || Job_Failed(_Cap, job) || render.Count <= 0) {
		Fail_Job(job);
		return false;
	}
	// The region less its border must sit inside the instance word encoding (origin + 15 >= 0).
	if (render.BoundsX < -15 || render.BoundsY < -15 || render.Width <= 0 || render.Height <= 0
		|| render.Width > 512 || render.Height > 512) {
		Fail_Job(job);
		return false;
	}
	Section const * secs[VoxelGpuRender::MAX_SECTIONS] = {};
	for (int i = 0; i < render.Count; i++) {
		VoxelGpuSection const & s = render.Sections[i];
		secs[i] = Ensure_Section(s.VoxLib, s.Layer, s.Info);
		if (secs[i] == nullptr) {
			_Stats.NoSection++;
			Fail_Job(job);
			return false;
		}
	}
	int sx = 0;
	int sy = 0;
	if (!_ScratchPack.Alloc(render.Width + 2, render.Height + 2, sx, sy)) {
		_Stats.NoScratch++;
		Fail_Job(job);
		return false;
	}

	Comp comp;
	comp.Job = job;
	comp.Rx = render.BoundsX;
	comp.Ry = render.BoundsY;
	comp.Rw = render.Width;
	comp.Rh = render.Height;
	comp.Sx = sx;
	comp.Sy = sy;
	comp.Px = x;
	comp.Py = y;
	comp.FirstInst = int(_Cap.Insts.size());
	comp.Insts = render.Count;
	if (_HiOn && !_HiScratchPack.Alloc(HI_SCALE * (render.Width + 2), HI_SCALE * (render.Height + 2), comp.HiSx, comp.HiSy)) {
		comp.HiSx = -1;
		comp.HiSy = -1;
		_Stats.HiNoScratch++;
	}
	uint32_t const hi_origin = (comp.HiSx >= 0) ? (uint32_t(comp.HiSx) | (uint32_t(comp.HiSy) << 16)) : HI_NONE;

	for (int i = 0; i < render.Count; i++) {
		VoxelGpuSection const & s = render.Sections[i];
		VoxelLibrary::LayerInfoStruct const & li = s.VoxLib->Get_Layer_Info(s.Layer, s.Info);
		VoxelRenderOrientation const & o = VoxelRenderOrientations[s.Orientation];
		uint32_t const flags = (o.Reversed ? 1u : 0u) | (o.ZIndexFactor ? 2u : 0u) | (o.YIndexFactor ? 4u : 0u);
		Inst inst;
		std::memset(inst.W, 0, sizeof(inst.W));
		for (int k = 0; k < 4; k++) {
			inst.W[k] = uint32_t(s.T[k][0]) | (uint32_t(s.T[k][1]) << 16);
			std::memcpy(&inst.W[10 + k], &s.Lift[k], sizeof(uint32_t));
		}
		inst.W[4] = uint32_t(li.XSize) | (uint32_t(li.YSize) << 8) | (uint32_t(li.ZSize) << 16) | (flags << 24);
		inst.W[5] = uint32_t(i);
		inst.W[6] = uint32_t(render.BoundsX - 1 + 16) | (uint32_t(render.BoundsY - 1 + 16) << 16);
		inst.W[7] = uint32_t(render.Width + 2) | (uint32_t(render.Height + 2) << 16);
		inst.W[8] = uint32_t(sx) | (uint32_t(sy) << 16);
		inst.W[9] = uint32_t(_Cap.Tables.size());
		if (_HiOn) {
			inst.W[14] = hi_origin;
		}
		inst.Buffer = secs[i]->Buffer.idx;
		inst.Voxels = secs[i]->Voxels;
		_Cap.Tables.insert(_Cap.Tables.end(), s.Shade, s.Shade + 256);
		_Cap.Insts.push_back(inst);
	}
	_Cap.Comps.push_back(comp);
	_Cap.Jobs[size_t(job)].Comps++;
	return true;
}


bool GpuVoxel_Job_Image(int job, Rect & image)
{
	if (job < 0 || job >= int(_Cap.Jobs.size())) {
		return false;
	}
	Job const & j = _Cap.Jobs[size_t(job)];
	if (j.Comps <= 0) {
		return false;
	}
	Rect r;
	for (int k = 0; k < j.Comps; k++) {
		Comp const & c = _Cap.Comps[size_t(j.FirstComp + k)];
		Rect const cr(c.Px, c.Py, c.Rw, c.Rh);
		r = (k == 0) ? cr : Union(r, cr);
	}
	if (j.HasClip) {
		r = Intersect(r, j.Clip);
	}
	image = r;
	return r.Is_Valid();
}


void GpuVoxel_Begin_Frame(void)
{
	_Cap.Clear();
	_CurrentJob = -1;
	_ScratchPack.Init(SCRATCH_W, SCRATCH_H, 0);

	// Smooth vehicles: a local display setting, Modern HD look only (the Classic look stays exact).
	_HiWanted = _Ready && Options.VoxelSupersample && Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD;
	_HiOn = _HiWanted && Init_Hi_Once() && !_HiNeedFullClear;
	if (_HiOn) {
		_HiScratchPack.Init(HI_SCRATCH_W, HI_SCRATCH_H, 0);
	}
}


void GpuVoxel_Bake(void)
{
	_Baked.Clear();
	_BakedPending = false;
	_HiBaked = false;
	if (!_HiWanted && (_HiReady || _HiTried)) {
		Release_Hi();							// The option was turned off: its memory goes back now.
	}
	if (_Cap.Jobs.empty() || !_Ready) {
		_Cap.Clear();
		return;
	}
	int qx = 0;
	int qy = 0;
	int qsize = 0;
	uint16_t tex = 0;
	bool const page = GpuSprite_Gpu_Voxel_Page(&tex, &qx, &qy, &qsize);
	_PagePack.Init(qsize, qsize, 1);
	bool const hi = _HiOn && _HiReady;
	if (hi) {
		_HiPagePack.Init(HI_PAGE_W, HI_PAGE_H, 1);
	}

	/*
	 * Jobs keep their indices (the records name them); only placed jobs take components and
	 * instances into the baked lists, in their order.
	 */
	_Baked.Jobs = _Cap.Jobs;
	for (size_t ji = 0; ji < _Baked.Jobs.size(); ji++) {
		Job & j = _Baked.Jobs[ji];
		int const first = j.FirstComp;
		int const count = j.Comps;
		j.Placed = false;
		j.FirstComp = int(_Baked.Comps.size());
		j.Comps = 0;
		if (!page || Job_Failed(_Cap, int(ji)) || !j.Closed || count <= 0) {
			continue;
		}
		Rect image;
		for (int k = 0; k < count; k++) {
			Comp const & c = _Cap.Comps[size_t(first + k)];
			Rect const cr(c.Px, c.Py, c.Rw, c.Rh);
			image = (k == 0) ? cr : Union(image, cr);
		}
		if (j.HasClip) {
			image = Intersect(image, j.Clip);
		}
		int px = 0;
		int py = 0;
		if (!image.Is_Valid() || !_PagePack.Alloc(image.Width, image.Height, px, py)) {
			_Stats.Unplaced++;
			continue;
		}
		j.Image = image;
		j.PageX = qx + px;
		j.PageY = qy + py;
		j.Placed = true;
		_Stats.Drawn++;
		j.HiPlaced = false;
		if (hi) {
			bool all = true;
			for (int k = 0; k < count; k++) {
				all = all && _Cap.Comps[size_t(first + k)].HiSx >= 0;
			}
			int hx = 0;
			int hy = 0;
			if (all && _HiPagePack.Alloc(HI_SCALE * image.Width, HI_SCALE * image.Height, hx, hy)) {
				j.HiPlaced = true;
				j.HiX = hx;
				j.HiY = hy;
				_HiBaked = true;
				_Stats.HiDrawn++;
			} else if (all) {
				_Stats.HiUnplaced++;
			}
		}
		for (int k = 0; k < count; k++) {
			Comp c = _Cap.Comps[size_t(first + k)];
			int const fi = int(_Baked.Insts.size());
			for (int i = 0; i < c.Insts; i++) {
				Inst inst = _Cap.Insts[size_t(c.FirstInst + i)];
				uint32_t const table = inst.W[9];
				inst.W[9] = uint32_t(_Baked.Tables.size());
				_Baked.Tables.insert(_Baked.Tables.end(), _Cap.Tables.begin() + table, _Cap.Tables.begin() + table + 256);
				_Baked.Insts.push_back(inst);
				_Stats.Voxels += inst.Voxels;
			}
			c.FirstInst = fi;
			_Baked.Comps.push_back(c);
			j.Comps++;
		}
	}
	_Stats.Comps += uint32_t(_Baked.Comps.size());
	_Stats.Insts += uint32_t(_Baked.Insts.size());
	_BakedPending = !_Baked.Comps.empty();
	_Cap.Clear();
	_CurrentJob = -1;
}


bool GpuVoxel_Job_Place(int job, int & page_x, int & page_y)
{
	if (job < 0 || job >= int(_Baked.Jobs.size())) {
		return false;
	}
	Job const & j = _Baked.Jobs[size_t(job)];
	if (!j.Placed) {
		return false;
	}
	page_x = j.PageX - j.Image.X;
	page_y = j.PageY - j.Image.Y;
	return true;
}


bool GpuVoxel_Job_Hi(int job, int & hi_x, int & hi_y, int & scale)
{
	if (!_HiBaked || !bgfx::isValid(_HiPage) || job < 0 || job >= int(_Baked.Jobs.size())) {
		return false;
	}
	Job const & j = _Baked.Jobs[size_t(job)];
	if (!j.Placed || !j.HiPlaced) {
		return false;
	}
	hi_x = j.HiX - HI_SCALE * j.Image.X;
	hi_y = j.HiY - HI_SCALE * j.Image.Y;
	scale = HI_SCALE;
	return true;
}


bool GpuVoxel_Hi_Page(uint16_t * tex_idx, int * width, int * height, int * scale)
{
	if (!_HiReady || !bgfx::isValid(_HiPage)) {
		return false;
	}
	if (tex_idx != nullptr) *tex_idx = _HiPage.idx;
	if (width != nullptr) *width = HI_PAGE_W;
	if (height != nullptr) *height = HI_PAGE_H;
	if (scale != nullptr) *scale = HI_SCALE;
	return true;
}


void GpuVoxel_Submit(uint16_t view)
{
	FrameProf::Scope prof(FrameProf::S_Voxel_Sub);
	if (_Ready && _NeedFullClear) {
		// Pass 4 over the whole scratch as one area (rectangle size + 2 = the scratch size).
		std::vector<uint32_t> whole(COMP_WORDS, 0u);
		whole[1] = uint32_t(SCRATCH_W - 2) | (uint32_t(SCRATCH_H - 2) << 16);
		if (Upload(_CompBuf, whole)) {
			float const params[4] = { 0.0f, 0.0f, float(SCRATCH_W), float(SCRATCH_H) };
			bgfx::setUniform(_Params, params);
			bgfx::setBuffer(0, _CompBuf.Handle, bgfx::Access::Read);
			bgfx::setBuffer(1, _KeyBuf, bgfx::Access::ReadWrite);
			bgfx::setBuffer(2, _TexelBuf, bgfx::Access::ReadWrite);
			bgfx::setBuffer(3, _LiftBuf, bgfx::Access::ReadWrite);
			bgfx::dispatch(bgfx::ViewId(view), _ProgClear, uint32_t(SCRATCH_W) / 8u, uint32_t(SCRATCH_H) / 8u, 1);
			_NeedFullClear = false;
		}
		_BakedPending = false;	// Nothing was captured while the scratch was not ready.
	}
	if (_HiReady && _HiNeedFullClear) {
		// The hi clear pass over the whole hi scratch as one area (its size + 2, times the scale).
		std::vector<uint32_t> whole(COMP_WORDS, 0u);
		whole[1] = uint32_t(HI_SCRATCH_W / HI_SCALE - 2) | (uint32_t(HI_SCRATCH_H / HI_SCALE - 2) << 16);
		whole[4] = 0u;
		// Its own buffer: a buffer takes one upload per frame, and the comp buffer may carry this frame's 1x areas.
		if (Upload(_HiJobBuf, whole)) {
			float const params[4] = { 0.0f, 0.0f, float(HI_SCRATCH_W), float(HI_SCALE) };
			bgfx::setUniform(_Params, params);
			bgfx::setBuffer(0, _HiJobBuf.Handle, bgfx::Access::Read);
			bgfx::setBuffer(1, _HiKeyBuf, bgfx::Access::ReadWrite);
			bgfx::setBuffer(2, _HiTexelBuf, bgfx::Access::ReadWrite);
			bgfx::dispatch(bgfx::ViewId(view), _ProgHiClear, uint32_t(HI_SCRATCH_W) / 8u, uint32_t(HI_SCRATCH_H) / 8u, 1);
			_HiNeedFullClear = false;
		}
		_HiBaked = false;		// Nothing larger was captured while the hi scratch was not ready.
	}
	if (_Ready && _BakedPending) {
		uint16_t tex_idx = 0;
		int qx = 0;
		int qy = 0;
		int qsize = 0;
		if (GpuSprite_Gpu_Voxel_Page(&tex_idx, &qx, &qy, &qsize) && Ensure_Depth_Page(qsize)) {
			bgfx::TextureHandle page;
			page.idx = tex_idx;

			// The VPL, once per palette.
			if (_VplSerial != VoxelTc::PaletteSerial || _VplSerial == 0) {
				std::vector<uint32_t> vpl(size_t(MAX_PALETTE_LOOKUP_ENTRIES) * VOXEL_PALETTE_SIZE);
				for (int r = 0; r < MAX_PALETTE_LOOKUP_ENTRIES; r++) {
					for (int c = 0; c < VOXEL_PALETTE_SIZE; c++) {
						vpl[size_t(r) * VOXEL_PALETTE_SIZE + size_t(c)] = VoxelPaletteTranslateTable[r][c];
					}
				}
				bgfx::update(_VplBuf, 0, bgfx::copy(vpl.data(), uint32_t(vpl.size() * 4u)));
				_VplSerial = VoxelTc::PaletteSerial;
			}

			// Instances grouped by section, so each section is one dispatch per pass.
			std::vector<uint32_t> order(_Baked.Insts.size());
			for (uint32_t i = 0; i < order.size(); i++) {
				order[i] = i;
			}
			std::stable_sort(order.begin(), order.end(), [](uint32_t a, uint32_t b) {
				return _Baked.Insts[a].Buffer < _Baked.Insts[b].Buffer;
			});
			std::vector<uint32_t> inst_words;
			inst_words.reserve(order.size() * INST_WORDS);
			struct Group { uint16_t Buffer; uint32_t Voxels; uint32_t First; uint32_t Count; };
			std::vector<Group> groups;
			for (uint32_t k = 0; k < order.size(); k++) {
				Inst const & inst = _Baked.Insts[order[k]];
				inst_words.insert(inst_words.end(), inst.W, inst.W + INST_WORDS);
				if (groups.empty() || groups.back().Buffer != inst.Buffer) {
					groups.push_back({ inst.Buffer, inst.Voxels, k, 0u });
				}
				groups.back().Count++;
			}

			std::vector<uint32_t> comp_words;
			comp_words.reserve(_Baked.Comps.size() * COMP_WORDS);
			uint32_t max_aw = 0;
			uint32_t max_ah = 0;
			for (Comp const & c : _Baked.Comps) {
				Job const & j = _Baked.Jobs[size_t(c.Job)];
				uint32_t const w[COMP_WORDS] = {
					uint32_t(c.Rx + 16) | (uint32_t(c.Ry + 16) << 16),
					uint32_t(c.Rw) | (uint32_t(c.Rh) << 16),
					uint32_t(c.Sx) | (uint32_t(c.Sy) << 16),
					uint32_t(c.Px - j.Image.X + 32768) | (uint32_t(c.Py - j.Image.Y + 32768) << 16),
					_HiBaked ? ((c.HiSx >= 0) ? (uint32_t(c.HiSx) | (uint32_t(c.HiSy) << 16)) : HI_NONE) : 0u,
					0u, 0u, 0u
				};
				comp_words.insert(comp_words.end(), w, w + COMP_WORDS);
				max_aw = std::max<uint32_t>(max_aw, uint32_t(c.Rw + 2));
				max_ah = std::max<uint32_t>(max_ah, uint32_t(c.Rh + 2));
			}
			std::vector<uint32_t> job_words;
			uint32_t max_jw = 0;
			uint32_t max_jh = 0;
			for (Job const & j : _Baked.Jobs) {
				if (!j.Placed) {
					continue;
				}
				uint32_t const w[JOB_WORDS] = {
					uint32_t(j.PageX) | (uint32_t(j.PageY) << 16),
					uint32_t(j.Image.Width) | (uint32_t(j.Image.Height) << 16),
					uint32_t(j.FirstComp) | (uint32_t(j.Comps) << 16),
					0u
				};
				job_words.insert(job_words.end(), w, w + JOB_WORDS);
				max_jw = std::max<uint32_t>(max_jw, uint32_t(j.Image.Width));
				max_jh = std::max<uint32_t>(max_jh, uint32_t(j.Image.Height));
			}

			if (Upload(_InstBuf, inst_words) && Upload(_TableBuf, _Baked.Tables) && Upload(_CompBuf, comp_words) && Upload(_JobBuf, job_words)) {
				float const sw = float(SCRATCH_W);
				for (Group const & g : groups) {
					bgfx::IndexBufferHandle vox;
					vox.idx = g.Buffer;
					float const params[4] = { float(g.First), float(g.Voxels), sw, float(SCRATCH_H) };
					bgfx::setUniform(_Params, params);
					bgfx::setBuffer(0, vox, bgfx::Access::Read);
					bgfx::setBuffer(1, _InstBuf.Handle, bgfx::Access::Read);
					bgfx::setBuffer(2, _KeyBuf, bgfx::Access::ReadWrite);
					bgfx::dispatch(bgfx::ViewId(view), _ProgKey, (g.Voxels + 63u) / 64u, g.Count, 1);
				}
				for (Group const & g : groups) {
					bgfx::IndexBufferHandle vox;
					vox.idx = g.Buffer;
					float const params[4] = { float(g.First), float(g.Voxels), sw, float(SCRATCH_H) };
					bgfx::setUniform(_Params, params);
					bgfx::setBuffer(0, vox, bgfx::Access::Read);
					bgfx::setBuffer(1, _InstBuf.Handle, bgfx::Access::Read);
					bgfx::setBuffer(2, _KeyBuf, bgfx::Access::Read);
					bgfx::setBuffer(3, _TableBuf.Handle, bgfx::Access::Read);
					bgfx::setBuffer(4, _VplBuf, bgfx::Access::Read);
					bgfx::setBuffer(5, _TexelBuf, bgfx::Access::ReadWrite);
					bgfx::setBuffer(6, _LiftBuf, bgfx::Access::ReadWrite);
					bgfx::dispatch(bgfx::ViewId(view), _ProgTexel, (g.Voxels + 63u) / 64u, g.Count, 1);
				}
				uint32_t const jobs = uint32_t(job_words.size() / JOB_WORDS);
				if (jobs > 0) {
					// x, y: the quadrant's top left on the page (the depth page holds the quadrant alone).
					float const params[4] = { float(qx), float(qy), sw, float(SCRATCH_H) };
					bgfx::setUniform(_Params, params);
					bgfx::setBuffer(0, _TexelBuf, bgfx::Access::Read);
					bgfx::setBuffer(1, _CompBuf.Handle, bgfx::Access::Read);
					bgfx::setBuffer(2, _JobBuf.Handle, bgfx::Access::Read);
					bgfx::setImage(3, page, 0, bgfx::Access::Write, bgfx::TextureFormat::RGBA8);
					bgfx::setBuffer(4, _LiftBuf, bgfx::Access::Read);
					bgfx::setImage(5, _DepthPage, 0, bgfx::Access::Write, bgfx::TextureFormat::RGBA8);
					bgfx::dispatch(bgfx::ViewId(view), _ProgFill, (max_jw + 7u) / 8u, (max_jh + 7u) / 8u, jobs);
				}
				uint32_t const comps = uint32_t(_Baked.Comps.size());
				if (comps > 0) {
					float const params[4] = { 0.0f, 0.0f, sw, float(SCRATCH_H) };
					bgfx::setUniform(_Params, params);
					bgfx::setBuffer(0, _CompBuf.Handle, bgfx::Access::Read);
					bgfx::setBuffer(1, _KeyBuf, bgfx::Access::ReadWrite);
					bgfx::setBuffer(2, _TexelBuf, bgfx::Access::ReadWrite);
					bgfx::setBuffer(3, _LiftBuf, bgfx::Access::ReadWrite);
					bgfx::dispatch(bgfx::ViewId(view), _ProgClear, (max_aw + 7u) / 8u, (max_ah + 7u) / 8u, comps);
				}
				/*
				 * Smooth vehicles: the same instances again at HI_SCALE into the hi scratch (each voxel's splat
				 * and the pinhole fill grown with the scale), the larger images onto the hi page, and the hi
				 * areas back to zero. The 1x passes above are unchanged.
				 */
				std::vector<uint32_t> hi_job_words;
				for (Job const & j : _Baked.Jobs) {
					if (!j.Placed || !j.HiPlaced) {
						continue;
					}
					uint32_t const w[JOB_WORDS] = {
						uint32_t(j.HiX) | (uint32_t(j.HiY) << 16),
						uint32_t(j.Image.Width) | (uint32_t(j.Image.Height) << 16),
						uint32_t(j.FirstComp) | (uint32_t(j.Comps) << 16),
						0u
					};
					hi_job_words.insert(hi_job_words.end(), w, w + JOB_WORDS);
				}
				if (_HiBaked && _HiReady && !hi_job_words.empty() && Upload(_HiJobBuf, hi_job_words)) {
					float const hsw = float(HI_SCRATCH_W);
					float const hs = float(HI_SCALE);
					for (Group const & g : groups) {
						bgfx::IndexBufferHandle vox;
						vox.idx = g.Buffer;
						float const params[4] = { float(g.First), float(g.Voxels), hsw, hs };
						bgfx::setUniform(_Params, params);
						bgfx::setBuffer(0, vox, bgfx::Access::Read);
						bgfx::setBuffer(1, _InstBuf.Handle, bgfx::Access::Read);
						bgfx::setBuffer(2, _HiKeyBuf, bgfx::Access::ReadWrite);
						bgfx::dispatch(bgfx::ViewId(view), _ProgHiKey, (g.Voxels + 63u) / 64u, g.Count, 1);
					}
					for (Group const & g : groups) {
						bgfx::IndexBufferHandle vox;
						vox.idx = g.Buffer;
						float const params[4] = { float(g.First), float(g.Voxels), hsw, hs };
						bgfx::setUniform(_Params, params);
						bgfx::setBuffer(0, vox, bgfx::Access::Read);
						bgfx::setBuffer(1, _InstBuf.Handle, bgfx::Access::Read);
						bgfx::setBuffer(2, _HiKeyBuf, bgfx::Access::Read);
						bgfx::setBuffer(3, _TableBuf.Handle, bgfx::Access::Read);
						bgfx::setBuffer(4, _VplBuf, bgfx::Access::Read);
						bgfx::setBuffer(5, _HiTexelBuf, bgfx::Access::ReadWrite);
						bgfx::dispatch(bgfx::ViewId(view), _ProgHiTexel, (g.Voxels + 63u) / 64u, g.Count, 1);
					}
					uint32_t const hi_jobs = uint32_t(hi_job_words.size() / JOB_WORDS);
					{
						float const params[4] = { 0.0f, 0.0f, hsw, hs };
						bgfx::setUniform(_Params, params);
						bgfx::setBuffer(0, _HiTexelBuf, bgfx::Access::Read);
						bgfx::setBuffer(1, _CompBuf.Handle, bgfx::Access::Read);
						bgfx::setBuffer(2, _HiJobBuf.Handle, bgfx::Access::Read);
						bgfx::setImage(3, _HiPage, 0, bgfx::Access::Write, bgfx::TextureFormat::RGBA8);
						bgfx::dispatch(bgfx::ViewId(view), _ProgHiFill, (max_jw * uint32_t(HI_SCALE) + 7u) / 8u, (max_jh * uint32_t(HI_SCALE) + 7u) / 8u, hi_jobs);
					}
					if (comps > 0) {
						float const params[4] = { 0.0f, 0.0f, hsw, hs };
						bgfx::setUniform(_Params, params);
						bgfx::setBuffer(0, _CompBuf.Handle, bgfx::Access::Read);
						bgfx::setBuffer(1, _HiKeyBuf, bgfx::Access::ReadWrite);
						bgfx::setBuffer(2, _HiTexelBuf, bgfx::Access::ReadWrite);
						bgfx::dispatch(bgfx::ViewId(view), _ProgHiClear, (max_aw * uint32_t(HI_SCALE) + 7u) / 8u, (max_ah * uint32_t(HI_SCALE) + 7u) / 8u, comps);
					}
				}
			}
		}
		_Stats.Frames++;
	}
	/*
	 * Each baked frame is dispatched once; a second present of the same bake draws the page as it
	 * is (the images are already there).
	 */
	_BakedPending = false;
	for (bgfx::IndexBufferHandle h : _DestroyAfterSubmit) {
		if (bgfx::isValid(h)) {
			bgfx::destroy(h);
		}
	}
	_DestroyAfterSubmit.clear();
}


void GpuVoxel_Log(void)
{
	if (!_Ready || (_Stats.Jobs == 0 && _Stats.Frames == 0)) {
		return;
	}
	DebugString("[GPUVOXEL] frames=%u jobs=%u drawn=%u failed=%u unplaced=%u no_scratch=%u no_section=%u renders=%u sections=%u voxels=%llu resident_sections=%u resident_kb=%u\n",
		_Stats.Frames, _Stats.Jobs, _Stats.Drawn, _Stats.Failed, _Stats.Unplaced, _Stats.NoScratch, _Stats.NoSection,
		_Stats.Comps, _Stats.Insts, (unsigned long long)_Stats.Voxels, unsigned(_Sections.size()), unsigned(_SectionBytes / 1024u));
	// Smooth vehicles: images per frame at each scale (x1 counts every drawn image not also made larger) and the memory held for them.
	if (_HiWanted || _HiReady) {
		float const frames = float(std::max<uint32_t>(_Stats.Frames, 1u));
		DebugString("[GPUVOXEL] smooth scale=%d x%d_per_frame=%.1f x1_per_frame=%.1f hi_no_scratch=%u hi_unplaced=%u hi_kb=%u\n",
			HI_SCALE, HI_SCALE, float(_Stats.HiDrawn) / frames, float(_Stats.Drawn - std::min(_Stats.HiDrawn, _Stats.Drawn)) / frames,
			_Stats.HiNoScratch, _Stats.HiUnplaced, unsigned(Hi_Bytes() / 1024u));
	}
	_Stats = Stats();
}


void GpuVoxel_Shutdown(void)
{
	auto const kill_prog = [](bgfx::ProgramHandle & h) { if (bgfx::isValid(h)) { bgfx::destroy(h); } h = BGFX_INVALID_HANDLE; };
	auto const kill_dib = [](bgfx::DynamicIndexBufferHandle & h) { if (bgfx::isValid(h)) { bgfx::destroy(h); } h = BGFX_INVALID_HANDLE; };
	kill_prog(_ProgKey);
	kill_prog(_ProgTexel);
	kill_prog(_ProgFill);
	kill_prog(_ProgClear);
	if (bgfx::isValid(_Params)) {
		bgfx::destroy(_Params);
	}
	_Params = BGFX_INVALID_HANDLE;
	kill_dib(_KeyBuf);
	kill_dib(_TexelBuf);
	kill_dib(_LiftBuf);
	kill_dib(_VplBuf);
	if (bgfx::isValid(_DepthPage)) {
		bgfx::destroy(_DepthPage);
	}
	_DepthPage = BGFX_INVALID_HANDLE;
	_DepthPageSize = 0;
	kill_dib(_InstBuf.Handle);
	kill_dib(_TableBuf.Handle);
	kill_dib(_CompBuf.Handle);
	kill_dib(_JobBuf.Handle);
	_InstBuf.Capacity = _TableBuf.Capacity = _CompBuf.Capacity = _JobBuf.Capacity = 0;
	for (auto & kv : _Sections) {
		if (bgfx::isValid(kv.second.Buffer)) {
			bgfx::destroy(kv.second.Buffer);
		}
	}
	_Sections.clear();
	for (bgfx::IndexBufferHandle h : _DestroyAfterSubmit) {
		if (bgfx::isValid(h)) {
			bgfx::destroy(h);
		}
	}
	_DestroyAfterSubmit.clear();
	_SectionBytes = 0;
	Release_Hi();
	_HiWanted = false;
	_Cap.Clear();
	_Baked.Clear();
	_BakedPending = false;
	_CurrentJob = -1;
	if (VoxelDraw_Resolve_Hook == &Resolve_Hd_Library) {
		VoxelDraw_Resolve_Hook = nullptr;
	}
	if (VoxelLibrary_Clear_Hook == &Forget_Library) {
		VoxelLibrary_Clear_Hook = nullptr;
	}
	_HdVoxels.clear();
	_Ready = false;
	_Tried = false;
	_VplSerial = 0;
}
