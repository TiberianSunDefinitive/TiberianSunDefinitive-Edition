#include "voxelalt.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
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

std::string Read_File(std::string const & rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return std::string();
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return ss.str();
}

std::string Slice_Function(std::string const & text, char const * start_marker, char const * end_marker)
{
	std::size_t const start = text.find(start_marker);
	if (start == std::string::npos) {
		std::fprintf(stderr, "FAIL: missing start marker: %s\n", start_marker);
		++g_failures;
		return std::string();
	}
	std::size_t const end = text.find(end_marker, start + std::strlen(start_marker));
	if (end == std::string::npos) {
		return text.substr(start);
	}
	return text.substr(start, end - start);
}

void Test_Default_Water_Alt(void)
{
	Check(VoxelAlt::Default_Water_Alt("APC"), "APC defaults to WaterAlt=yes");
	Check(VoxelAlt::Default_Water_Alt("apc"), "apc case-insensitive defaults to WaterAlt=yes");
	Check(VoxelAlt::Default_Water_Alt("Apc"), "Apc mixed case defaults to WaterAlt=yes");
	Check(!VoxelAlt::Default_Water_Alt("MCV"), "MCV defaults to WaterAlt=no");
	Check(!VoxelAlt::Default_Water_Alt("MTNK"), "MTNK defaults to WaterAlt=no");
	Check(!VoxelAlt::Default_Water_Alt("APC2"), "APC2 does not match APC");
	Check(!VoxelAlt::Default_Water_Alt("XAPC"), "XAPC does not match APC");
	Check(!VoxelAlt::Default_Water_Alt(""), "empty name defaults to WaterAlt=no");
	Check(!VoxelAlt::Default_Water_Alt(nullptr), "null name defaults to WaterAlt=no");
}

void Test_Should_Use_Water_Model(void)
{
	int const level_h = 104;
	int const heights[] = {-10, 0, level_h - 1, level_h, level_h + 50};
	for (int b_alt = 0; b_alt <= 1; ++b_alt) {
		for (int b_has = 0; b_has <= 1; ++b_has) {
			for (int b_water = 0; b_water <= 1; ++b_water) {
				for (int b_bridge = 0; b_bridge <= 1; ++b_bridge) {
					for (int b_carried = 0; b_carried <= 1; ++b_carried) {
						for (int h : heights) {
							bool const expected = (b_carried == 0) && (b_alt != 0) && (b_has != 0) && (b_water != 0) && (b_bridge == 0) && (h < level_h);
							bool const actual = VoxelAlt::Should_Use_Water_Model(
								b_alt != 0, b_has != 0, b_water != 0, b_bridge != 0, h, level_h, b_carried != 0);
							Check(actual == expected, "Should_Use_Water_Model truth table mismatch");
						}
					}
				}
			}
		}
	}
}

void Test_Format_Part_Name(void)
{
	char buf[32] = {};
	Check(VoxelAlt::Format_Part_Name("APC", "W", buf, sizeof(buf)) && std::strcmp(buf, "APCW") == 0, "Format APCW");
	Check(VoxelAlt::Format_Part_Name("HTNK", "TUR", buf, sizeof(buf)) && std::strcmp(buf, "HTNKTUR") == 0, "Format HTNKTUR");
	Check(VoxelAlt::Format_Part_Name("HTNK", "BARL", buf, sizeof(buf)) && std::strcmp(buf, "HTNKBARL") == 0, "Format HTNKBARL");
	Check(VoxelAlt::Format_Part_Name("HVR", nullptr, buf, sizeof(buf)) && std::strcmp(buf, "HVR") == 0, "Format null suffix");

	char tiny[5] = {};
	Check(!VoxelAlt::Format_Part_Name("HTNK", "BARL", tiny, sizeof(tiny)), "Format rejects truncated buffer");
	Check(!VoxelAlt::Format_Part_Name("", "W", buf, sizeof(buf)), "Format rejects empty graphic name");
	Check(!VoxelAlt::Format_Part_Name(nullptr, "W", buf, sizeof(buf)), "Format rejects null graphic name");
	Check(!VoxelAlt::Format_Part_Name("APC", "W", nullptr, 8), "Format rejects null output buffer");
	Check(!VoxelAlt::Format_Part_Name("APC", "W", buf, 0), "Format rejects zero output size");
}

void Test_Resolve_Load_Outcome(void)
{
	for (int wt = 0; wt <= 1; ++wt) {
		for (int to = 0; to <= 1; ++to) {
			for (int wb = 0; wb <= 1; ++wb) {
				for (int bo = 0; bo <= 1; ++bo) {
					for (int ww = 0; ww <= 1; ++ww) {
						for (int wo = 0; wo <= 1; ++wo) {
							VoxelAlt::LoadOutcome const bad = VoxelAlt::Resolve_Load_Outcome(
								false, wt != 0, to != 0, wb != 0, bo != 0, ww != 0, wo != 0);
							Check(!bad.KeepBody && !bad.KeepTurret && !bad.KeepBarrel && !bad.KeepWater,
								"failed body discards all parts");

							VoxelAlt::LoadOutcome const ok = VoxelAlt::Resolve_Load_Outcome(
								true, wt != 0, to != 0, wb != 0, bo != 0, ww != 0, wo != 0);
							Check(ok.KeepBody, "valid body always kept when optional parts fail");
							Check(ok.KeepTurret == (wt != 0 && to != 0), "turret kept independently");
							Check(ok.KeepBarrel == (wb != 0 && bo != 0), "barrel kept independently");
							Check(ok.KeepWater == (ww != 0 && wo != 0), "water kept independently");
						}
					}
				}
			}
		}
	}
	VoxelAlt::LoadOutcome const turreted_water = VoxelAlt::Resolve_Load_Outcome(true, true, true, true, true, true, true);
	Check(turreted_water.KeepBody && turreted_water.KeepTurret && turreted_water.KeepBarrel && turreted_water.KeepWater,
		"turreted WaterAlt unit retains both turret and water models");
}

void Test_Source_Contracts(void)
{
	std::string const objtype_h = Read_File("code/objtype.h");
	std::string const objtype_cpp = Read_File("code/objtype.cpp");
	std::string const unit_cpp = Read_File("code/unit.cpp");
	std::string const rules_cpp = Read_File("code/rules.cpp");

	Check(objtype_h.find("VoxelDataStruct WaterVoxel;") != std::string::npos, "ObjectTypeClass carries separate WaterVoxel");
	Check(objtype_h.find("VoxelIndexClass WaterVoxelIndex;") != std::string::npos, "ObjectTypeClass carries WaterVoxelIndex");
	Check(objtype_h.find("bool IsWaterAlt;") != std::string::npos, "ObjectTypeClass carries IsWaterAlt");
	Check(objtype_h.find("WaterVoxelIndex.Clear();") != std::string::npos, "Clear_Voxel_Index clears WaterVoxelIndex");

	std::string const serialize = Slice_Function(objtype_cpp, "void ObjectTypeClass::Serialize(", "void ObjectTypeClass::Post_Load(");
	Check(serialize.find("IsWaterAlt") == std::string::npos, "IsWaterAlt excluded from ObjectTypeClass::Serialize");
	Check(serialize.find("stream.Serialize(WaterVoxel") == std::string::npos, "WaterVoxel excluded from ObjectTypeClass::Serialize");

	std::string const post_load = Slice_Function(objtype_cpp, "void ObjectTypeClass::Post_Load(", "ObjectTypeClass const * ObjectTypeClass::From_Name(");
	Check(post_load.find("delete WaterVoxel.VoxLib;") != std::string::npos, "Post_Load releases WaterVoxel.VoxLib");
	Check(post_load.find("delete WaterVoxel.MotLib;") != std::string::npos, "Post_Load releases WaterVoxel.MotLib");

	std::string const fetch_voxel = Slice_Function(objtype_cpp, "void ObjectTypeClass::Fetch_Voxel_Image(", "void ObjectTypeClass::Fetch_Aux_Voxel_Image(");
	Check(fetch_voxel.find("Load_Voxel_Part(buffer, utype->AuxVoxel)") != std::string::npos, "turret loads independently");
	Check(fetch_voxel.find("Load_Voxel_Part(buffer, utype->AuxVoxel2)") != std::string::npos, "barrel loads independently");
	Check(fetch_voxel.find("Load_Voxel_Part(buffer, WaterVoxel)") != std::string::npos, "water loads independently into WaterVoxel");
	Check(fetch_voxel.find("if (IsWaterAlt && VoxelAlt::Format_Part_Name") != std::string::npos, "water load does not exclude turreted units");

	std::string const read_ini = Slice_Function(objtype_cpp, "bool ObjectTypeClass::Read_INI(", "void ObjectTypeClass::Read_Local_Water_Alt(");
	Check(read_ini.find("\"WaterAlt\"") != std::string::npos, "ObjectTypeClass::Read_INI reads WaterAlt");

	std::string const draw_voxel = Slice_Function(unit_cpp, "void UnitClass::Unit_Draw_Voxel(", "Draw_Voxel(Class->AuxVoxel2, frame");
	Check(draw_voxel.find("VoxelAlt::Should_Use_Water_Model(") != std::string::npos, "Unit_Draw_Voxel uses VoxelAlt::Should_Use_Water_Model");
	Check(draw_voxel.find("Draw_Voxel(Class->WaterVoxel,") != std::string::npos, "Unit_Draw_Voxel draws Class->WaterVoxel");
	Check(draw_voxel.find("Draw_Voxel_Shadow(Class->Voxel,") != std::string::npos, "Draw_Voxel_Shadow stays on Class->Voxel");
	Check(draw_voxel.find("strcmp(Class->IniName, \"APC\")") == std::string::npos, "no hardcoded APC check remains in Unit_Draw_Voxel");
	Check(draw_voxel.find("Random_Pick") == std::string::npos && draw_voxel.find("RandomNumber") == std::string::npos,
		"Unit_Draw_Voxel water selection uses zero simulation RNG");

	std::string const restore = Slice_Function(rules_cpp, "void RulesClass::Restore_Local_Presentation(", "void RulesClass::Apply_Voxel_Light(");
	Check(restore.find("Default_Water_Alt") != std::string::npos, "Restore_Local_Presentation resets IsWaterAlt");
	Check(restore.find("Read_Local_Water_Alt(ini)") != std::string::npos, "Restore_Local_Presentation reads local WaterAlt");

	Check(draw_voxel.find("GpuMesh_Has_Model(water_name)") != std::string::npos,
		"Unit_Draw_Voxel checks 3D water-alt model when WaterVoxel is absent");
	std::string const vehicle3d_cpp = Read_File("code/vehicle3d.cpp");
	Check(vehicle3d_cpp.find("GpuMesh_Has_Model(water_name)") != std::string::npos,
		"Vehicle3D transport water lookup checks 3D water-alt model");

	Check(!VoxelAlt::Should_Use_NoSpawn_Model(false, true, true, 0), "NoSpawnAlt disabled keeps normal voxel");
	Check(!VoxelAlt::Should_Use_NoSpawn_Model(true, false, true, 0), "missing NoSpawn voxel keeps normal voxel");
	Check(!VoxelAlt::Should_Use_NoSpawn_Model(true, true, false, 0), "non-spawner keeps normal voxel");
	Check(!VoxelAlt::Should_Use_NoSpawn_Model(true, true, true, 1), "docked spawn keeps normal voxel");
	Check(VoxelAlt::Should_Use_NoSpawn_Model(true, true, true, 0), "empty spawner with NoSpawnAlt uses alternate voxel");
	Check(VoxelAlt::Should_Use_NoSpawn_Model(true, true, true, -1), "negative docked count treated as empty");
}

}

int main(void)
{
	Test_Default_Water_Alt();
	Test_Should_Use_Water_Model();
	Test_Format_Part_Name();
	Test_Resolve_Load_Outcome();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "VoxelAltTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("VoxelAltTest PASSED\n");
	return EXIT_SUCCESS;
}
