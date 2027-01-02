/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "voxmeta.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

bool Near(float a, float b)
{
	return std::fabs(a - b) < 1.0e-4f;
}

std::string Read_File(char const * rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return {};
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return ss.str();
}

void Test_Parse_And_Lookup(void)
{
	char const * sample =
		"; Option A zero-pixel voxel metadata\r\n"
		"[APCW]\r\n"
		"XSize=38\r\n"
		"YSize=20\r\n"
		"ZSize=7\r\n"
		"LayerCount=1\r\n"
		"HvaFrames=1\r\n"
		"CenterX=19.0\r\n"
		"CenterY=10.5\r\n"
		"MaxSize=38\r\n"
		"Scale=0.0833333\r\n"
		"BoxMin=-18.1645,-9.7457,6.5970\r\n"
		"BoxMax=19.4286,9.7457,13.2525\r\n"
		"\n"
		"[HMEC]\n"
		"XSize=14\n"
		"YSize=13\n"
		"ZSize=5\n"
		"LayerCount=13\n"
		"HvaFrames=16\n"
		"CenterX=7.0\n"
		"CenterY=7.0\n"
		"MaxSize=53\n"
		"\n"
		"[oh07]\n"
		"XSize=49\n"
		"YSize=42\n"
		"ZSize=18\n"
		"HvaFrames=16\n"
		"\n"
		"[TINY]\n"
		"XSize=3\n"
		"YSize=4\n"
		"ZSize=5\n";

	VoxMeta::Table table;
	Check(table.Load_Text(sample) == 4, "parses all four sections");
	Check(table.Loaded(), "table marked loaded");

	VoxMeta::Entry const * apcw = table.Find("dir/apcw.vxl");
	Check(apcw != nullptr, "normalizes path/extension/case on lookup");
	if (apcw != nullptr) {
		Check(apcw->XSize == 38 && apcw->YSize == 20 && apcw->ZSize == 7, "APCW dimensions");
		Check(Near(apcw->CenterX, 19.0f) && Near(apcw->CenterY, 10.5f), "APCW centers");
		Check(apcw->MaxSize == 38 && apcw->HvaFrames == 1, "APCW max size and HVA frames");
		float corners[8][3] = {};
		Check(VoxMeta::Compute_Box_Corners(*apcw, corners), "APCW box corners available");
		Check(Near(corners[0][0], -18.1645f) && Near(corners[0][2], 6.5970f), "APCW min corner");
		Check(Near(corners[7][0], 19.4286f) && Near(corners[7][2], 13.2525f), "APCW max corner");
	}

	VoxMeta::Entry const * hmec = table.Find("hmec");
	Check(hmec != nullptr && hmec->MaxSize == 53 && hmec->LayerCount == 13 && hmec->HvaFrames == 16,
		"HMEC keeps explicit multi-layer MaxSize=53");

	VoxMeta::Entry const * oh07 = table.Find("OH07");
	Check(oh07 != nullptr && Near(oh07->CenterX, 24.5f) && Near(oh07->CenterY, 21.5f) && oh07->MaxSize == 49 && oh07->HvaFrames == 16,
		"OH07 derives CenterX=24.5, CenterY=21.5, MaxSize=49 when omitted");

	VoxMeta::Entry const * tiny = table.Find("TINY");
	Check(tiny != nullptr && tiny->MaxSize == 8, "MaxSize clamps minimum to 8");

	Check(table.Find("MISSING") == nullptr, "missing entry returns null");
	Check(table.Find(nullptr) == nullptr, "null key returns null");

	table.Clear();
	Check(!table.Loaded() && table.Size() == 0, "Clear resets table");
}

void Test_Fallback_Priority(void)
{
	VoxMeta::Entry meta;
	meta.XSize = 40;
	meta.YSize = 20;
	meta.ZSize = 10;
	meta.HvaFrames = 16;
	VoxMeta::Finalize_Entry(meta);

	float cx = 0.0f;
	float cy = 0.0f;
	Check(VoxMeta::Resolve_Center(true, 12.0f, 8.5f, &meta, cx, cy) && Near(cx, 12.0f) && Near(cy, 8.5f),
		"live VXL center beats VOXMETA");
	Check(VoxMeta::Resolve_Center(false, 12.0f, 8.5f, &meta, cx, cy) && Near(cx, 20.0f) && Near(cy, 10.5f),
		"VOXMETA center supplies value when VXL is absent");
	Check(!VoxMeta::Resolve_Center(false, 0.0f, 0.0f, nullptr, cx, cy),
		"missing live VXL and VOXMETA returns false for center");

	int max_sz = 0;
	Check(VoxMeta::Resolve_Max_Size(true, 60, &meta, max_sz) && max_sz == 60,
		"live VXL MaxSize beats VOXMETA");
	Check(VoxMeta::Resolve_Max_Size(false, 0, &meta, max_sz) && max_sz == 40,
		"VOXMETA MaxSize supplies value when VXL is absent");
	Check(!VoxMeta::Resolve_Max_Size(false, 0, nullptr, max_sz),
		"missing live VXL and VOXMETA returns false for MaxSize");

	Check(VoxMeta::Resolve_Hva_Frames(8, &meta) == 8, "live HVA frame count beats VOXMETA");
	Check(VoxMeta::Resolve_Hva_Frames(0, &meta) == 16, "VOXMETA HvaFrames supplies value when HVA is absent");
	Check(VoxMeta::Resolve_Hva_Frames(0, nullptr) == 0, "missing live HVA and VOXMETA returns 0");
}

void Test_Source_Contracts(void)
{
	std::string const init_cpp = Read_File("code/init.cpp");
	Check(init_cpp.find("assert(vplres == 0)") == std::string::npos, "init.cpp removes hard VOXELS.VPL assert");
	Check(init_cpp.find("Init_VoxMeta()") != std::string::npos, "init.cpp loads VOXMETA.INI at startup");

	std::string const techno_cpp = Read_File("code/techno.cpp");
	Check(techno_cpp.find("VoxMeta::Global().Find(TClass->Graphic_Name())") != std::string::npos,
		"Is_Voxel_Loaded keeps rocking gate deterministic without VXL");

	std::string const ionblast_cpp = Read_File("code/ionblast.cpp");
	Check(ionblast_cpp.find("occupier->Is_Voxel_Loaded()") != std::string::npos,
		"ionblast.cpp shares Is_Voxel_Loaded rocking gate");

	std::string const unit_cpp = Read_File("code/unit.cpp");
	Check(unit_cpp.find("Vehicle3D::Has_Candidate(*Class)") != std::string::npos,
		"unit.cpp enters 3D voxel draw path without VoxLib");
	Check(unit_cpp.find("VoxMeta::Resolve_Hva_Frames") != std::string::npos,
		"unit.cpp guards MotLib with VoxMeta HvaFrames fallback");

	std::string const aircraft_cpp = Read_File("code/aircraft.cpp");
	Check(aircraft_cpp.find("Vehicle3D::Has_Candidate(*Class)") != std::string::npos,
		"aircraft.cpp gates draw and selectables on 3D candidate");
	Check(aircraft_cpp.find("GpuSprite_Set_Copy_Only") == std::string::npos,
		"aircraft.cpp drops voxel mirror copy fallback");

	std::string const gpumesh_h = Read_File("code/gpumesh.h");
	std::string const gpumesh_cpp = Read_File("code/gpumesh.cpp");
	Check(gpumesh_h.find("GpuMesh_Set_Ghost(") != std::string::npos && gpumesh_h.find("bool Ghost = false;") != std::string::npos,
		"gpumesh.h exposes clean ghost overlay hook");
	Check(gpumesh_cpp.find("e.Inst.Flies && e.Inst.GroundShadow") != std::string::npos,
		"gpumesh.cpp mirrors 3D fliers over water");

	std::string const collapsefx_cpp = Read_File("code/collapsefx.cpp");
	Check(collapsefx_cpp.find("GpuMesh_Node_List(") != std::string::npos,
		"collapsefx.cpp sources HMEC wreck pivots from TSM nodes when voxel absent");
}

}

int main(void)
{
	Test_Parse_And_Lookup();
	Test_Fallback_Priority();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "VoxMetaTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("VoxMetaTest PASSED\n");
	return EXIT_SUCCESS;
}
