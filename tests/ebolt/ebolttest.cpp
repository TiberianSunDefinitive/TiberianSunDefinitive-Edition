#include "eboltstyle.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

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

double Max_Perp_Distance(std::vector<EBoltStyle::Point3> const & pts, EBoltStyle::Point3 a, EBoltStyle::Point3 b)
{
	double const dx = static_cast<double>(b.X - a.X);
	double const dy = static_cast<double>(b.Y - a.Y);
	double const dz = static_cast<double>(b.Z - a.Z);
	double const len = std::sqrt(dx * dx + dy * dy + dz * dz);
	double worst = 0.0;
	for (EBoltStyle::Point3 const & p : pts) {
		double const px = static_cast<double>(p.X - a.X);
		double const py = static_cast<double>(p.Y - a.Y);
		double const pz = static_cast<double>(p.Z - a.Z);
		if (len <= 0.0) {
			double const d = std::sqrt(px * px + py * py + pz * pz);
			if (d > worst) worst = d;
			continue;
		}
		double const t = (px * dx + py * dy + pz * dz) / (len * len);
		double const ex = px - t * dx;
		double const ey = py - t * dy;
		double const ez = pz - t * dz;
		double const d = std::sqrt(ex * ex + ey * ey + ez * ez);
		if (d > worst) worst = d;
	}
	return worst;
}

void Test_Defaults_And_Clamping(void)
{
	EBoltStyle::BoltParams d;
	Check(d.SegmentCount == 8, "default segment count 8");
	Check(d.Lifetime == 17, "default lifetime 17");
	Check(d.Iterations == 1, "default iterations 1");
	Check(d.Deviation == 1.0f, "default deviation 1.0");
	Check(d.Colors[0] == (EBoltStyle::Rgb{255, 255, 255}), "default color 1 white");
	Check(d.Colors[1] == (EBoltStyle::Rgb{82, 81, 255}), "default color 2 blue");
	Check(d.Colors[2] == (EBoltStyle::Rgb{82, 81, 255}), "default color 3 blue");

	Check(EBoltStyle::Clamp_Segment_Count(-5) == 1, "negative segments clamp to 1");
	Check(EBoltStyle::Clamp_Segment_Count(0) == 1, "zero segments clamp to 1");
	Check(EBoltStyle::Clamp_Segment_Count(9999) == 64, "huge segments clamp to 64");

	Check(EBoltStyle::Clamp_Lifetime(-10) == 0, "negative lifetime clamps to 0");
	Check(EBoltStyle::Clamp_Lifetime(0) == 0, "zero lifetime stays 0");
	Check(EBoltStyle::Clamp_Lifetime(60) == 60, "lifetime 60 allowed");
	Check(EBoltStyle::Clamp_Lifetime(120) == 60, "lifetime > 60 clamps to 60");

	Check(EBoltStyle::Clamp_Iterations(-3) == 1, "negative iterations clamp to 1");
	Check(EBoltStyle::Clamp_Iterations(0) == 1, "zero iterations clamp to 1");
	Check(EBoltStyle::Clamp_Iterations(50) == 8, "iterations > 8 clamp to 8");

	Check(EBoltStyle::Clamp_Deviation(-2.0f) == 0.0f, "negative deviation clamps to 0");
	Check(EBoltStyle::Clamp_Deviation(25.0f) == 10.0f, "deviation > 10 clamps to 10");
	Check(EBoltStyle::Clamp_Deviation(std::numeric_limits<float>::quiet_NaN()) == 0.0f, "NaN deviation clamps to 0");
	Check(EBoltStyle::Clamp_Deviation(std::numeric_limits<float>::infinity()) == 0.0f, "+Inf deviation clamps to 0");
	Check(EBoltStyle::Clamp_Deviation(-std::numeric_limits<float>::infinity()) == 0.0f, "-Inf deviation clamps to 0");
}

void Test_Spawn_Expiry_And_Fade(void)
{
	Check(!EBoltStyle::Should_Spawn(false, 17), "disabled weapon does not spawn");
	Check(!EBoltStyle::Should_Spawn(true, 0), "lifetime 0 does not spawn");
	Check(!EBoltStyle::Should_Spawn(true, -5), "negative lifetime does not spawn");
	Check(EBoltStyle::Should_Spawn(true, 1), "lifetime 1 spawns");
	Check(EBoltStyle::Should_Spawn(true, 60), "lifetime 60 spawns");
	Check(EBoltStyle::Should_Spawn(true, 200), "lifetime > 60 clamps and spawns");

	Check(EBoltStyle::Is_Expired(0, 0), "lifetime 0 immediately expired");
	Check(EBoltStyle::Fade_Intensity(0, 0) == 0.0f, "lifetime 0 fade is 0");
	Check(EBoltStyle::Fade_Intensity(0, 17) == 1.0f, "age 0 fade is 1");
	Check(EBoltStyle::Fade_Intensity(-1, 17) == 1.0f, "negative age fade clamps to 1");
	for (int age = 0; age < 17; ++age) {
		Check(!EBoltStyle::Is_Expired(age, 17), "alive before lifetime");
		float const f = EBoltStyle::Fade_Intensity(age, 17);
		Check(f > 0.0f && f <= 1.0f, "fade in (0, 1] while alive");
		if (age > 0) {
			Check(f < EBoltStyle::Fade_Intensity(age - 1, 17), "fade monotonically decreases");
		}
	}
	Check(EBoltStyle::Is_Expired(17, 17), "expired at lifetime");
	Check(EBoltStyle::Fade_Intensity(17, 17) == 0.0f, "fade 0 at expiry");
	Check(EBoltStyle::Fade_Intensity(30, 17) == 0.0f, "fade 0 past expiry");
	Check(!EBoltStyle::Is_Expired(59, 120), "clamped 60 alive at 59");
	Check(EBoltStyle::Is_Expired(60, 120), "clamped 60 expired at 60");
}

void Test_Generate_Lines(void)
{
	EBoltStyle::Point3 const a{1000, 2000, 0};
	EBoltStyle::Point3 const b{2600, 2400, 128};

	int const segs[] = {1, 2, 3, 7, 8, 16, 64};
	int const iters[] = {1, 3, 8};
	for (int s : segs) {
		for (int it : iters) {
			EBoltStyle::BoltParams p;
			p.SegmentCount = s;
			p.Iterations = it;
			p.Colors[0] = EBoltStyle::Rgb{255, 10, 20};
			p.Colors[1] = EBoltStyle::Rgb{30, 255, 40};
			p.Colors[2] = EBoltStyle::Rgb{50, 60, 255};
			auto const lines = EBoltStyle::Generate_Lines(a, b, p, 12345u);
			Check(lines.size() == static_cast<std::size_t>(it * 3), "line count equals 3 * iterations");
			for (std::size_t idx = 0; idx < lines.size(); ++idx) {
				Check(lines[idx].Points.size() == static_cast<std::size_t>(s + 1), "vertex count equals segments + 1");
				Check(lines[idx].Points.front() == a && lines[idx].Points.back() == b, "endpoints pinned");
				Check(lines[idx].LineIndex == static_cast<int>(idx % 3), "line index order");
				Check(lines[idx].Iteration == static_cast<int>(idx / 3), "iteration order");
				Check(lines[idx].Color == p.Colors[idx % 3], "color order preserved");
			}
		}
	}

	EBoltStyle::BoltParams straight;
	straight.SegmentCount = 16;
	straight.Deviation = 0.0f;
	auto const straight_lines = EBoltStyle::Generate_Lines(a, b, straight, 99u);
	for (auto const & poly : straight_lines) {
		Check(Max_Perp_Distance(poly.Points, a, b) <= 1.5, "deviation 0 stays straight");
	}

	EBoltStyle::BoltParams low_dev;
	low_dev.SegmentCount = 16;
	low_dev.Deviation = 0.5f;
	EBoltStyle::BoltParams high_dev = low_dev;
	high_dev.Deviation = 3.0f;
	auto const l1 = EBoltStyle::Generate_Lines(a, b, low_dev, 777u);
	auto const l2 = EBoltStyle::Generate_Lines(a, b, high_dev, 777u);
	Check(Max_Perp_Distance(l1[1].Points, a, b) > 1.0, "positive deviation creates jag");
	Check(Max_Perp_Distance(l2[1].Points, a, b) > Max_Perp_Distance(l1[1].Points, a, b), "larger deviation increases jag");

	auto const repeat = EBoltStyle::Generate_Lines(a, b, low_dev, 777u);
	auto const other = EBoltStyle::Generate_Lines(a, b, low_dev, 778u);
	Check(repeat[0].Points == l1[0].Points, "same seed reproduces identical geometry");
	Check(other[0].Points != l1[0].Points, "different seed varies geometry");

	EBoltStyle::BoltParams huge = high_dev;
	huge.Deviation = 50.0f;
	auto const far_lines = EBoltStyle::Generate_Lines({0, 0, 0}, {100000, 100000, 0}, huge, 42u);
	Check(Max_Perp_Distance(far_lines[1].Points, {0, 0, 0}, {100000, 100000, 0}) < 6000.0, "deviation bounded on huge spans");

	auto const degen = EBoltStyle::Generate_Lines(a, a, high_dev, 42u);
	for (auto const & poly : degen) {
		for (auto const & pt : poly.Points) {
			Check(pt == a, "zero-length bolt stays pinned to origin");
		}
	}
}

void Test_Source_Contracts(void)
{
	std::string const weapon_h = Read_File("code/weapon.h");
	std::string const weapon_cpp = Read_File("code/weapon.cpp");
	std::string const ebolt_h = Read_File("code/ebolt.h");
	std::string const ebolt_cpp = Read_File("code/ebolt.cpp");
	std::string const eboltstyle_h = Read_File("code/eboltstyle.h");
	std::string const techno_cpp = Read_File("code/techno.cpp");
	std::string const logic_cpp = Read_File("code/logic.cpp");
	std::string const tactical_cpp = Read_File("code/tactical.cpp");
	std::string const init_cpp = Read_File("code/init.cpp");
	std::string const scenario_cpp = Read_File("code/scenario.cpp");
	std::string const rules_cpp = Read_File("code/rules.cpp");
	std::string const shaderfx_cpp = Read_File("code/shaderfx.cpp");

	char const * keys[] = {
		"IsElectricBolt", "EBoltSegmentCount", "EBoltLifetime",
		"EBoltIterations", "EBoltDeviation", "EBoltColor1",
		"EBoltColor2", "EBoltColor3"
	};
	std::string const serialize = Slice_Function(weapon_cpp, "void WeaponTypeClass::Serialize(", "void WeaponTypeClass::Compute_CRC(");
	std::string const crc = Slice_Function(weapon_cpp, "void WeaponTypeClass::Compute_CRC(", "WeaponTypeClass * WeaponTypeClass::Find_Or_Make(");
	std::string const read_ini = Slice_Function(weapon_cpp, "bool WeaponTypeClass::Read_INI(", "void WeaponTypeClass::Read_Single_Burst_Report(");
	std::string const read_local = Slice_Function(weapon_cpp, "void WeaponTypeClass::Read_Local_Electric_Bolt(", "void WeaponTypeClass::Init_Max_Speed(");
	for (char const * key : keys) {
		Check(weapon_h.find(key) != std::string::npos, "weapon.h declares electric bolt field");
		Check(read_ini.find(key) != std::string::npos, "WeaponTypeClass::Read_INI reads electric bolt key");
		Check(read_local.find(key) != std::string::npos, "Read_Local_Electric_Bolt reads electric bolt key");
		Check(serialize.find(key) == std::string::npos, "electric bolt key excluded from WeaponTypeClass::Serialize");
		Check(crc.find(key) == std::string::npos, "electric bolt key excluded from WeaponTypeClass::Compute_CRC");
		Check(rules_cpp.find(key) != std::string::npos, "Restore_Local_Presentation resets electric bolt field");
	}
	Check(weapon_h.find("bool IsElectric;") != std::string::npos, "existing Tesla IsElectric flag preserved");

	for (std::string const * src : {&ebolt_h, &ebolt_cpp, &eboltstyle_h}) {
		Check(src->find("Scen->RandomNumber") == std::string::npos, "no Scen->RandomNumber in ebolt");
		Check(src->find("Random_Pick") == std::string::npos, "no Random_Pick in ebolt");
		Check(src->find("Percent_Chance") == std::string::npos, "no Percent_Chance in ebolt");
		Check(src->find("Probability_Of") == std::string::npos, "no Probability_Of in ebolt");
	}
	Check(ebolt_cpp.find("IsFogOfWar") != std::string::npos && ebolt_cpp.find("Is_Fogged_Apparent") != std::string::npos,
		"EBoltDrawClass checks fog of war");
	Check(ebolt_cpp.find("ShaderFX::Electric_Bolt(*this)") != std::string::npos, "EBoltDrawClass integrates with ShaderFX");
	Check(shaderfx_cpp.find("bool ShaderFX::Electric_Bolt(") != std::string::npos, "ShaderFX implements Electric_Bolt");

	Check(techno_cpp.find("if (weapon->IsElectricBolt)") != std::string::npos, "Fire_At checks weapon->IsElectricBolt");
	Check(techno_cpp.find("EBoltDrawClass::Create(source, dest, zadjust, *weapon);") != std::string::npos, "Fire_At passes active weapon");
	Check(techno_cpp.find("Reduce_Ammunition();") != std::string::npos, "Fire_At keeps ammunition reduction");
	Check(logic_cpp.find("EBoltDrawClass::Update_All();") != std::string::npos, "logic updates electric bolts");
	Check(tactical_cpp.find("EBoltDrawClass::Draw_All();") != std::string::npos, "tactical draws electric bolts");
	Check(init_cpp.find("EBoltDrawClass::All_Clear();") != std::string::npos, "init clears electric bolts");
	Check(scenario_cpp.find("EBoltDrawClass::All_Clear();") != std::string::npos, "Clear_Scenario clears electric bolts");
	Check(rules_cpp.find("Read_Local_Electric_Bolt(ini)") != std::string::npos, "Restore_Local_Presentation reloads electric bolt keys");
}

}

int main(void)
{
	Test_Defaults_And_Clamping();
	Test_Spawn_Expiry_And_Fade();
	Test_Generate_Lines();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "EBoltTest FAILED (%d failures)\n", g_failures);
		return EXIT_FAILURE;
	}
	std::printf("EBoltTest PASSED\n");
	return EXIT_SUCCESS;
}
