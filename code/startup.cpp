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

/* $Header: /counterstrike/STARTUP.CPP 6     3/15/97 7:18p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : STARTUP.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : October 3, 1994                                              *
 *                                                                                             *
 *                  Last Update : September 30, 1996 [JLB]                                     *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Prog_End -- Cleans up library systems in prep for game exit.                              *
 *   main -- Initial startup routine (preps library systems).                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"
#include "audioengine.h"
#include "cliprecorder.h"
#include "updater/update_service.h"

#include "mainthread.h"

#include <math.h>

#include "_alpha.h"
#include "_command.h"
#include "_convert.h"
#include "_font.h"
#include "_keyboar.h"
#include "_mixfile.h"
#include "cutscenepath.h"
#include "updater/cutscene_pack.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_uicontrol.h"
#include "_winfix.h"
#include "_zbuffer.h"
#include "aircraft.h"
#include "airctype.h"
#include "aitrig.h"
#include "alphashp.h"
#include "anim.h"
#include "animtype.h"
#include "blight.h"
#include "brain.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "campaign.h"
#include "cell.h"
#include "chatspeech.h"
#include "classfactory.h"
#include "classlist.h"
#include "command.h"
#include "conquer.h"
#include "cstream.h"
#include "data.h"
#include "dbgprint.h"
#include "devsuite.h"
#include "discordrpc.h"
#include "dllver.h"
#include "drive.h"
#include "motorcycle.h"
#include "wheel.h"
#include "droppod.h"
#include "dsaudio.h"
#include "spatialaudio.h"
#include "dsurface.h"
#include "empulse.h"
#include "except.h"
#include "factory.h"
#include "fly.h"
#include "fog.h"
#include "gamedirs.h"
#include "profile.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "hud.h"
#include "hover.h"
#include "iblowfish.h"
#include "infantry.h"
#include "infatype.h"
#include "init.h"
#include "modemaps.h"
#include "ionblast.h"
#include "ipxmgr.h"
#include "isotype.h"
#include "jumpjet.h"
#include "knockback.h"
#include "language/language.h"
#include "airharvloco.h"
#include "leap.h"
#include "levitate.h"
#include "light.h"
#include "lightcon.h"
#include "mech.h"
#include "mixfile.h"
#include "misc.h"
#include "mpload.h"
#include "movie.h"
#include "msgloop.h"
#include "netdlg.h" // for Shutdown_Network.
#include "overlay.h"
#include "overtype.h"
#include "ovrlight.h"
#include "p2pportclient.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "ptype.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "script.h"
#include "session.h"
#include "shapeset.h"
#include "rocketloco.h"
#include "ship.h"
#include "side.h"
#include "sidebar.h"
#include "spawner.h"
#include "smudge.h"
#include "smudtype.h"
#include "sun.h"
#include "super.h"
#include "suprtype.h"
#include "surface.h"
#include "tactical.h"
#include "taction.h"
#include "uicontrol.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "teleport.h"
#include "terrain.h"
#include "terrtype.h"
#include "tevent.h"
#include "theme.h"
#include "tiberium.h"
#include "trigger.h"
#include "trigsound.h"
#include "templatedtext.h"
#include "trigtype.h"
#include "trim.h"
#include "tube.h"
#include "tunnel.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "vector.h"
#include "video.h"
#include "walk.h"
#include "warhead.h"
#include "wave.h"
#include "waypoint.h"
#include "weapon.h"
#include "win.h"
#include "winstub.h"
#include "wwfont.h"
#include "wwmouse.h"
#include "zbuffer.h"

#include <lzo/lzoconf.h>

#include <shellapi.h>

#include <conio.h>
#include <io.h>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdlib>
#include <string>
#include <type_traits>
#include <vector>

extern	HINSTANCE LanguageResources;

#define APP_GUID "29e3bb2a-2f36-11d3-a72c-0090272fa661"
#define AUTOPLAY_GUID "b350c6d2-2f36-11d3-a72c-0090272fa661"


#ifndef NO_BLOWFISH_DLL
const struct RegStruct {
	const GUID *clsid;
	const char *name;
} RegisterTheseDLLs[] = {
	{ &CLSID_BlowfishObject, "blowfish.dll" }
};
#endif

HANDLE AppMutex;
HANDLE AutoPlayMutex;

DynamicVectorClass<DWORD> RegisteredClasses;

//WinTimerClass * WinTimer;

/// <summary>
/// Destroys the drawing surfaces and drops the video mode.
/// This routine is used on the way out of the game so that the display is handed back to
/// Windows in a sane state, rather than left sitting in the game's own video mode.
/// </summary>
/// <remarks>It is safe to call this routine more than once; only the first call does any
/// work, since several shutdown paths lead here.</remarks>
void Reset_Surfaces(void)
{
	static bool surfaces_reset = false;

	if (!surfaces_reset) {
		if (HiddenSurface) {
			delete HiddenSurface;
			HiddenSurface = NULL;
		}
		if (AlternateSurface) {
			delete AlternateSurface;
			AlternateSurface = NULL;
		}
		if (TileSurface) {
			delete TileSurface;
			TileSurface = NULL;
		}
		if (SidebarSurface) {
			delete SidebarSurface;
			SidebarSurface = NULL;
		}
		if (CompositeSurface) {
			delete CompositeSurface;
			CompositeSurface = NULL;
		}
		if (VisibleSurface) {
			delete VisibleSurface;
			VisibleSurface = NULL;
		}

		Video_Shutdown();

		surfaces_reset = true;
	}
}

/// <summary>
/// Registers the game's COM classes with OLE.
/// This routine is called during startup, before anything that lives in the object
/// database can be created. It first ensures the support DLLs are present, asking any
/// that OLE cannot yet instantiate to register themselves, and then publishes a class
/// factory for every persistent game class so that objects can be created by CLSID. The
/// player is told by way of a message box if a support DLL could not be prepared.
/// </summary>
/// <returns>bool; Did the preparation fail? Note the sense -- true means trouble.</returns>
static bool RegisterClasses(void)
{

	bool failed = false;
#ifndef NO_BLOWFISH_DLL
	for (int i = 0; i < ARRAY_SIZE(RegisterTheseDLLs); i++) {
		IUnknownPtr ptr;
		HRESULT result = ptr.CreateInstance(*RegisterTheseDLLs[i].clsid, NULL, CLSCTX_ALL);
		failed = FAILED(result);
		if (failed) {
			failed = false;
			HINSTANCE hModule = LoadLibrary(RegisterTheseDLLs[i].name);
			if (hModule != NULL) {
				FARPROC fprocDllReg = (FARPROC)GetProcAddress(hModule, "DllRegisterServer");
				if (!fprocDllReg || (fprocDllReg(), FAILED(ptr.CreateInstance(*RegisterTheseDLLs[i].clsid, NULL, CLSCTX_ALL)))) {
					failed = true;
				}
				FreeLibrary(hModule);
			} else {
				failed = true;
			}
		}
		if (failed) {
			break;
		}
		ptr.Release();
	}
#endif

	DWORD dwRegister;
	IClassFactory *t;

	/// Handy macros to easily register the class factories.

	/// Register a class-object with OLE.
	#define REGISTER_CLASS(_class, _clsid) \
		{ \
			t = new TClassFactory<_class>; \
			if (SUCCEEDED(CoRegisterClassObject(_clsid, t, CLSCTX_INPROC_SERVER, REGCLS_MULTIPLEUSE, &dwRegister))) { \
				RegisteredClasses.Add(dwRegister); \
				ClassList::Add(_clsid, std::is_base_of_v<ILocomotion, _class>); \
			} \
		} \

	REGISTER_CLASS(CStreamClass, CLSID_CompressStream);
	REGISTER_CLASS(WaveClass, CLSID_WaveClass);
	REGISTER_CLASS(TerrainTypeClass, CLSID_TerrainTypeClass);
	REGISTER_CLASS(TerrainClass, CLSID_TerrainClass);
	REGISTER_CLASS(SuperWeaponTypeClass, CLSID_SuperWeaponTypeClass);
	REGISTER_CLASS(SuperClass, CLSID_SuperWeaponClass);
	REGISTER_CLASS(Tactical, CLSID_TacticalMapClass);
	REGISTER_CLASS(CellClass, CLSID_CellClass);
	REGISTER_CLASS(EMPulseClass, CLSID_EMPulseClass);
	REGISTER_CLASS(LightSourceClass, CLSID_LightSource);
	REGISTER_CLASS(SideClass, CLSID_SideClass);
	REGISTER_CLASS(TiberiumClass, CLSID_TiberiumClass);
	REGISTER_CLASS(TubeClass, CLSID_TubeClass);
	REGISTER_CLASS(CampaignClass, CLSID_CampaignClass);
	REGISTER_CLASS(BuildingLightClass, CLSID_BuildingLightClass);
	REGISTER_CLASS(WaypointPathClass, CLSID_WaypointPath);
	REGISTER_CLASS(TEventClass, CLSID_EventClass);
	REGISTER_CLASS(VoxelAnimTypeClass, CLSID_VoxelAnimTypeClass);
	REGISTER_CLASS(VoxelAnimClass, CLSID_VoxelAnimClass);
	REGISTER_CLASS(TActionClass, CLSID_ActionClass);
	REGISTER_CLASS(TriggerClass, CLSID_TriggerClass);
	REGISTER_CLASS(TriggerTypeClass, CLSID_TriggerTypeClass);
	REGISTER_CLASS(ScriptClass, CLSID_ScriptClass);
	REGISTER_CLASS(ScriptTypeClass, CLSID_ScriptTypeClass);
	REGISTER_CLASS(TagClass, CLSID_TagClass);
	REGISTER_CLASS(TagTypeClass, CLSID_TagTypeClass);
	REGISTER_CLASS(TeamClass, CLSID_TeamClass);
	REGISTER_CLASS(TeamTypeClass, CLSID_TeamTypeClass);
	REGISTER_CLASS(TaskForceClass, CLSID_TaskForceClass);
	REGISTER_CLASS(UnitTypeClass, CLSID_UnitTypeClass);
	REGISTER_CLASS(BuildingTypeClass, CLSID_BuildingTypeClass);
	REGISTER_CLASS(AircraftTypeClass, CLSID_AircraftTypeClass);
	REGISTER_CLASS(InfantryTypeClass, CLSID_InfantryTypeClass);
	REGISTER_CLASS(BulletTypeClass, CLSID_BulletTypeClass);
	REGISTER_CLASS(IsometricTileTypeClass, CLSID_IsometricTileTypeClass);
	REGISTER_CLASS(OverlayTypeClass, CLSID_OverlayTypeClass);
	REGISTER_CLASS(SmudgeTypeClass, CLSID_SmudgeTypeClass);
	REGISTER_CLASS(UnitClass, CLSID_UnitClass);
	REGISTER_CLASS(BuildingClass, CLSID_BuildingClass);
	REGISTER_CLASS(AircraftClass, CLSID_AircraftClass);
	REGISTER_CLASS(InfantryClass, CLSID_InfantryClass);
	REGISTER_CLASS(AnimClass, CLSID_AnimClass);
	REGISTER_CLASS(AnimTypeClass, CLSID_AnimTypeClass);
	REGISTER_CLASS(HouseTypeClass, CLSID_HouseTypeClass);
	REGISTER_CLASS(HouseClass, CLSID_HouseClass);
	REGISTER_CLASS(DriveLocomotionClass, CLSID_DriveLocomotion);
	REGISTER_CLASS(WheeledLocomotionClass, CLSID_WheeledLocomotion);
	REGISTER_CLASS(MotorcycleLocomotionClass, CLSID_MotorcycleLocomotion);
	REGISTER_CLASS(JumpjetLocomotionClass, CLSID_JumpjetLocomotion);
	REGISTER_CLASS(HoverLocomotionClass, CLSID_HoverLocomotion);
	REGISTER_CLASS(TunnelLocomotionClass, CLSID_TunnelLocomotion);
	REGISTER_CLASS(WalkLocomotionClass, CLSID_WalkLocomotion);
	REGISTER_CLASS(DropPodLocomotionClass, CLSID_BallisticLocomotion);
	REGISTER_CLASS(FlyLocomotionClass, CLSID_FlyerLocomotion);
	REGISTER_CLASS(TeleportLocomotionClass, CLSID_TeleportLocomotion);
	REGISTER_CLASS(MechLocomotionClass, CLSID_MechLocomotion);
	REGISTER_CLASS(LevitateLocomotionClass, CLSID_LevitateLocomotion);
	REGISTER_CLASS(LeapLocomotionClass, CLSID_LeapLocomotion);
	REGISTER_CLASS(KnockbackLocomotionClass, CLSID_KnockbackLocomotion);
	REGISTER_CLASS(AirHarvLocomotionClass, CLSID_AirHarvLocomotion);
	REGISTER_CLASS(ShipLocomotionClass, CLSID_ShipLocomotion);
	REGISTER_CLASS(RocketLocomotionClass, CLSID_RocketLocomotion);
	REGISTER_CLASS(BulletClass, CLSID_BulletClass);
	REGISTER_CLASS(FactoryClass, CLSID_FactoryClass);
	REGISTER_CLASS(WarheadTypeClass, CLSID_WarheadTypeClass);
	REGISTER_CLASS(WeaponTypeClass, CLSID_WeaponTypeClass);
	REGISTER_CLASS(ParticleClass, CLSID_ParticleClass);
	REGISTER_CLASS(ParticleTypeClass, CLSID_ParticleTypeClass);
	REGISTER_CLASS(ParticleSystemClass, CLSID_ParticleSystemClass);
	REGISTER_CLASS(ParticleSystemTypeClass, CLSID_ParticleSystemTypeClass);
	REGISTER_CLASS(AITriggerTypeClass, CLSID_AITriggerTypeClass);
	REGISTER_CLASS(NeuronClass, CLSID_NeuronClass);
	REGISTER_CLASS(FoggedObjectClass, CLSID_FoggedObjectClass);
	REGISTER_CLASS(AlphaShapeClass, CLSID_AlphaShapeClass);

	if (failed && !ModeMaps::Is_Worker()) {
		MessageBox(NULL, Fetch_String(TXT_PREPARECOM_FAILED), Fetch_String(TXT_SHORT_TITLE), MB_ICONEXCLAMATION);
	}

	return(failed);

}

/// <summary>
/// Builds the argument list the game parses from the command line the shell handed over.
/// The shell's own quoting decides where one argument ends and the next begins, so a
/// directory whose name holds spaces arrives as the single argument it was written as.
/// </summary>
/// <param name="path_to_exe">Full path to the running executable, which becomes the first
/// argument the way a DOS program received it.</param>
/// <param name="argv">Receives the argument array, which lasts as long as the process.</param>
/// <returns>The number of arguments, which is never less than one.</returns>
static int Build_Arguments(char const * path_to_exe, char ** & argv)
{
	static std::vector<std::string> arguments;
	static std::vector<char *> pointers;

	arguments.clear();
	pointers.clear();
	arguments.push_back(path_to_exe);

	int wide_count = 0;
	LPWSTR * wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_count);

	if (wide_argv != NULL) {
		// Index zero names the executable, which the caller has already established.
		for (int index = 1; index < wide_count; index++) {
			int length = WideCharToMultiByte(CP_ACP, 0, wide_argv[index], -1, NULL, 0, NULL, NULL);
			if (length <= 1) continue;

			std::string argument(length - 1, '\0');
			WideCharToMultiByte(CP_ACP, 0, wide_argv[index], -1, argument.data(), length, NULL, NULL);
			arguments.push_back(argument);
		}

		LocalFree(wide_argv);
	}

	for (std::string & argument : arguments) {
		pointers.push_back(argument.data());
	}

	argv = pointers.data();
	return((int)pointers.size());
}


// Spawner_Read_Background reads a fixed name. Keep that file private to this process.
static bool Preview_Background(void)
{
	wchar_t cwd[MAX_PATH];
	DWORD const n = GetCurrentDirectoryW(MAX_PATH, cwd);
	if (!n || n >= MAX_PATH) return false;
	CreateDirectoryW(L"Cache", nullptr);
	CreateDirectoryW(L"Cache\\Previews", nullptr);
	std::wstring const folder = L"Cache\\Previews\\Worker-" + std::to_wstring(GetCurrentProcessId());
	if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	if (!SetCurrentDirectoryW(folder.c_str())) {
		RemoveDirectoryW(folder.c_str());
		return false;
	}
	HANDLE file = CreateFileW(L"SPAWN.INI", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
	if (file != INVALID_HANDLE_VALUE) {
		char const settings[] = "[Benchmark]\r\nBackground=yes\r\n";
		DWORD written = 0;
		bool const ok = WriteFile(file, settings, sizeof(settings) - 1, &written, nullptr) && written == sizeof(settings) - 1;
		CloseHandle(file);
		if (ok) {
			Spawner_Request();
			Spawner_Read_Background();
		}
		DeleteFileW(L"SPAWN.INI");
	}
	if (!SetCurrentDirectoryW(cwd)) return false;
	RemoveDirectoryW(folder.c_str());
	return Spawner_Background();
}


static int Build_Previews(int argc, char ** argv)
{
	DWORD parent = 0, token = 0;
	int count = 1;
	for (int i = 1; i < argc; ++i) {
		if (stricmp(argv[i], "-BUILD_PREVIEWS") == 0 && i + 2 < argc && isdigit((unsigned char)argv[i + 1][0])) {
			parent = strtoul(argv[++i], nullptr, 10);
			token = strtoul(argv[++i], nullptr, 10);
		} else if (strnicmp(argv[i], "-DATADIR=", 9) == 0 || strnicmp(argv[i], "-USERDIR=", 9) == 0) {
			argv[count++] = argv[i];
		}
	}
	bool const opened = ModeMaps::Open_Worker(parent, token);
	struct WorkerCleanup {
		~WorkerCleanup() { ModeMaps::Stop_Worker(); }
	} cleanup;
	if (!opened) return ModeMaps::Stop_Requested() ? EXIT_SUCCESS : EXIT_FAILURE;
	if (ModeMaps::Stop_Requested()) return EXIT_SUCCESS;
	char path[_MAX_PATH], drive[_MAX_DRIVE], dir[_MAX_DIR];
	_splitpath(argv[0], drive, dir, nullptr, nullptr);
	_makepath(path, drive, dir, nullptr, nullptr);
	if (!SetCurrentDirectoryA(path) || !Preview_Background() || !Init_Language_Resources(false)) return EXIT_FAILURE;
	if (FAILED(OleInitialize(nullptr)) || RegisterClasses()) return EXIT_FAILURE;
	if (!Parse_Command_Line(count, argv) || !Apply_Game_Directories()) return EXIT_FAILURE;
	Init_Search_Folders();

	// Extra loose rule sets require an interactive choice inside Init_Game.
	for (auto const & name : Search_Files("RULE*.INI")) {
		if (stricmp(name.c_str(), "RULES.INI") != 0) {
			DebugString("Preview worker skipped: multiple rule sets require a selection.\n");
			return EXIT_FAILURE;
		}
	}

	// Init_Game needs a message queue, mouse geometry and CPU surfaces even for offscreen snapshots.
	MainWindow = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 640, 480, HWND_MESSAGE, nullptr, ProgramInstance, nullptr);
	if (!MainWindow) return EXIT_FAILURE;
	GameInFocus = true;
	WindowedMode = true;
	Options.ScreenWidth = VideoModeWidth = 640;
	Options.ScreenHeight = VideoModeHeight = 480;
	VisibleRect = Rect(0, 0, VideoModeWidth, VideoModeHeight);
	Keyboard = new KeyboardClass();
	VisibleSurface = DSurface::Create_Primary();
	Rect const side(0, 0, Hud_Side_Width(), VisibleRect.Height);
	Rect const field(0, 0, VisibleRect.Width - side.Width, VisibleRect.Height);
	if (!VisibleSurface || !Allocate_Surfaces(VisibleRect, field, field, side, false)) return EXIT_FAILURE;
	LogicalSurface = HiddenSurface;
	DepthBuffer = new ZBuffer(TacticalRect);
	DepthBuffer->Set_Scroll(ZBUFFER_MAX);
	AlphaBuffer = new ABuffer(TacticalRect);
	MouseCursor = new WWMouseClass(MainWindow);
	atexit(Prog_End);
	if (ModeMaps::Stop_Requested()) return EXIT_SUCCESS;
	if (Init_Game(count, argv) != 0) return EXIT_FAILURE;
	if (ModeMaps::Stop_Requested()) return EXIT_SUCCESS;
	return (ModeMaps::Run_Worker() || ModeMaps::Stop_Requested()) ? EXIT_SUCCESS : EXIT_FAILURE;
}


/***********************************************************************************************
 * main -- Initial startup routine (preps library systems).                                    *
 *                                                                                             *
 *    This is the routine that is first called when the program starts up. It basically        *
 *    handles the command line parsing and setting up library systems.                         *
 *                                                                                             *
 * INPUT:   argc  -- Number of command line arguments.                                         *
 *                                                                                             *
 *          argv  -- Pointer to array of command line argument strings.                        *
 *                                                                                             *
 * OUTPUT:  Returns with execution failure code (if any).                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/20/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int CALLBACK WinMain ( HINSTANCE instance , HINSTANCE , char * , int command_show )
{
	int		argc;       //Command line argument count
	char **	argv;       //Pointers to command line arguments
	char	path_to_exe[MAX_PATH];
	char	buffer[512];

#ifdef STEVES_NEW_CATCHER
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF|_CRTDBG_LEAK_CHECK_DF);
#endif

#if defined(_M_X64)
	// The runtime's sin, cos and pow differ in the last bit between its FMA3 and plain code, and
	// the simulation calls them, so every machine must take the plain path. This comes before any
	// call that could reach them.
	_set_FMA3_enable(0);
#endif

	MAIN_THREAD_REGISTER();

	// First, so that everything after it is covered, including the rest of this function.
	Install_Exception_Handler();

	ProgramInstance = instance;

	GetModuleFileName(instance, &path_to_exe[0], sizeof(path_to_exe));
	argc = Build_Arguments(path_to_exe, argv);
	bool build_previews = false;
	bool devbench_arg = false;
	for (int index = 1; index < argc; index++) {
		if (stricmp(argv[index], "-BUILD_PREVIEWS") == 0) {
			build_previews = true;
		} else if (strnicmp(argv[index], "-DEVBENCH", 9) == 0) {
			devbench_arg = true;
		}
	}

#ifdef _DEBUG
	if (build_previews) {
		// Prevent lazy DebugString() calls in the hidden preview worker from allocating a visible console.
		AttachConsole(ATTACH_PARENT_PROCESS);
	} else {
		Debug_Init();
		Exception_Register_Log_File(Debug_Log_File_Name());
	}
#else
	Debug_Init();

	// Handed over now because the exception path may not ask the logger for anything: the
	// thread that crashed may be the one holding the logger's lock.
	Exception_Register_Log_File(Debug_Log_File_Name());
#endif

	// LZO asks for this before any codec call. It validates rather than initializes, and a
	// vendored static build cannot fail it, but thirdparty/lzo is upgraded in place and a
	// later release may expect the call.
	int const lzo_status = lzo_init();
	if (lzo_status != LZO_E_OK) {
		DebugString("lzo_init failed with %d.\n", lzo_status);
		if (!build_previews) {
			MessageBox(NULL, "The compression library failed its startup check. This build is faulty.", "OpenTS", MB_OK | MB_ICONERROR);
		}
		return(EXIT_FAILURE);
	}

	if (build_previews) {
		return Build_Previews(argc, argv);
	}

	// Headless dev suite / net benchmark (-DEVBENCH) runs without Language.dll, window, or assets.
	{
		if (devbench_arg) {
			char drive[_MAX_DRIVE];
			char path[_MAX_PATH];
			char dir[_MAX_DIR];
			_splitpath(argv[0], drive, dir, NULL, NULL);
			_makepath(path, drive, dir, NULL, NULL);
			SetCurrentDirectory(path);

			Parse_Command_Line(argc, argv);
			if (DevSuite::Has_Cli_Request()) {
				DevSuite::RunConfig cfg;
				cfg.ProfileFilter = DevSuite::Cli_Profile_Filter();
				cfg.RunExternalCTest = DevSuite::Cli_Run_CTest();
				cfg.WriteReportFile = true;
				cfg.LogToDebug = true;
				cfg.NowMs = [](void *) -> double {
					return(static_cast<double>(Monotonic_Milliseconds()));
				};
				DevSuite::Report const report = DevSuite::Run(cfg);
				HANDLE stdout_handle = GetStdHandle(STD_OUTPUT_HANDLE);
				if (stdout_handle != NULL && stdout_handle != INVALID_HANDLE_VALUE) {
					DWORD wrote = 0;
					WriteFile(stdout_handle, report.FormattedText.data(),
						static_cast<DWORD>(report.FormattedText.size()), &wrote, NULL);
				}
				return(report.AllPassed ? EXIT_SUCCESS : EXIT_FAILURE);
			}
		}
	}

	// Before the wait below, because the lobby closes its copy of the socket only after this.
	Spawner_Take_Link();

	/*
	 * Create a mutex with a unique name to TibSun in order to determine if
	 * our app is already running.
	 *
	 * WARNING: DO NOT use this number for any other application except TibSun
	 */
	AppMutex = ::CreateMutex (NULL, FALSE, APP_GUID);

	/*
	 * A match started from the in-game CnCNet lobby is launched by the copy that ran the
	 * lobby, which is still closing down; the spawned copy waits for it rather than bailing.
	 */
	if (::GetLastError() == ERROR_ALREADY_EXISTS) {
		std::string command = GetCommandLineA();
		std::transform(command.begin(), command.end(), command.begin(), [](unsigned char ch) {return((char)toupper(ch));});
		if (command.find("-SPAWN") != std::string::npos) {
			for (int tries = 0; tries < 60; tries++) {
				if (AppMutex != NULL) {
					CloseHandle(AppMutex);
				}
				::Sleep(250);
				AppMutex = ::CreateMutex(NULL, FALSE, APP_GUID);
				if (::GetLastError() != ERROR_ALREADY_EXISTS) {
					break;
				}
			}
		}
	}

	// A soak test runs two copies on one machine; -MULTIINSTANCE lets the second one start.
	bool allow_second_instance = false;
	{
		std::string command = GetCommandLineA();
		std::transform(command.begin(), command.end(), command.begin(), [](unsigned char ch) {return((char)toupper(ch));});
		allow_second_instance = command.find("-MULTIINSTANCE") != std::string::npos;
	}

	//
	// Is there already an instance of this app somewhere?
	//
	if (!allow_second_instance && ::GetLastError () == ERROR_ALREADY_EXISTS) {
		//
		// Find the previous instance
		//
		HWND main_wnd = ::FindWindow (APP_GUID, NULL);
		if (main_wnd != NULL) {
			::SetForegroundWindow (main_wnd);
			::ShowWindow (main_wnd, SW_RESTORE);
		}
		if (AppMutex != NULL) {
			CloseHandle(AppMutex);
			AppMutex = NULL;
		}
		DebugString("TibSun is already running...Bail!\n");
		return(EXIT_SUCCESS);
	} else {

		DebugString("Create AppMutex okay.\n");

		//
		// Obtain the mutex unique to the Renegade AutoPlay application.
		//
		// WARNING: DO NOT use this number for any other application except Renegade AutoPlay
		//
		do
		{
			//
			// Attempt to open the mutex
			//
			AutoPlayMutex = ::OpenMutex (MUTEX_ALL_ACCESS, FALSE, AUTOPLAY_GUID);
			if (AutoPlayMutex != NULL) {
				DebugString( "Waiting for Autoplay to quit!\n");
				if (::WaitForSingleObject (AutoPlayMutex, 30000) == WAIT_FAILED) {
					DebugString ("Failed waiting for AutoPlayMutex\n");
					::CloseHandle (AutoPlayMutex);
					AutoPlayMutex = NULL;
				}
			}

			/*
			 * Create a mutex with a name unique to the TibSun AutoPlay application.
			 * This prevents the autoplay from running since it cannot get the mutex.
			 * TibSun needs both of these mutexs before it is allowed to run.
			 */
			if (AutoPlayMutex == NULL) {
				AutoPlayMutex = CreateMutex (NULL, FALSE, AUTOPLAY_GUID);
				if (GetLastError () == ERROR_ALREADY_EXISTS) {
					CloseHandle (AutoPlayMutex);
					AutoPlayMutex = NULL;
					Sleep (2500);
				} else {
					DebugString("Create AutoPlayMutex.\n");
				}
			}
		} while (AutoPlayMutex == NULL);

		DebugString ("Got AutoPlayMutex okay.\n");
	}

	atexit(Prog_End);

	if (!Init_Language_Resources(true)) {
		return(EXIT_SUCCESS);
	}

	if (GetDllVersion("comctl32.dll") < PACKVERSION(4, 70)) {
		sprintf(buffer, Fetch_String(TXT_DLL_INVALID), "comctl32.dll", 4, 70, "comctl32.dll");
		MessageBox(NULL, buffer, Fetch_String(TXT_SHORT_TITLE), MB_ICONERROR);
		exit(EXIT_FAILURE);
	}

	OleInitialize(NULL);

	if (RegisterClasses()) {
		exit(EXIT_FAILURE);
	}

	/*
	**	Get the full path to the .EXE
	*/
	GetModuleFileName (instance, &path_to_exe[0], sizeof(path_to_exe));

	/*
	**	Get pointers to command line arguments just like if we were in DOS
	**
	*/
	argc = Build_Arguments(path_to_exe, argv);

	/*
	**	Change directory to the where the executable is located. Handle the
	**	case where there is no path attached to argv[0].
	*/
	char drive[_MAX_DRIVE];
	char path[_MAX_PATH];
	char dir[_MAX_DIR];
	_splitpath(argv[0], drive, dir, NULL, NULL);
	_makepath(path, drive, dir, NULL, NULL);
	SetCurrentDirectory(path);

	int error_code = EXIT_FAILURE;

	if (Parse_Command_Line(argc, argv) && Apply_Game_Directories()) {

		Exception_Run_Immediate_Test();

		/*
		 * Before anything is read, so that every file the game goes on to open is looked
		 * for where this deployment actually keeps it.
		 */
		Init_Search_Folders();

		// The player's own files, saved games and key bindings among them, live in the
		// active profile, so it is chosen before any of them is read.
		Profiles.Init(Profile_Request());

		// The recording's name was settled during static initialization, before there was
		// anywhere for a player's files to go. Naming it again settles it where it belongs.
		Session.RecordFile.Set_Name("RECORD.BIN");

		CDFileClass *cfile = new CDFileClass(CONFIG_FILE_NAME);

		ConfigINI.Load(*cfile, false);

		// The player's own options and multiplayer identity come before anything reads them.
		Profiles.Overlay_Options(ConfigINI);

		Options.ScreenWidth = ConfigINI.Get_Int("Video", "ScreenWidth", Options.ScreenWidth);
		Options.ScreenHeight = ConfigINI.Get_Int("Video", "ScreenHeight", Options.ScreenHeight);

		/*
		 * These are wanted before the window and the renderer exist, which is well
		 * before the rest of the settings are read.
		 */
		Options.Fullscreen = ConfigINI.Get_Bool("Video", "Fullscreen", Options.Fullscreen);
		Options.WindowWidth = ConfigINI.Get_Int("Video", "WindowWidth", Options.WindowWidth);
		Options.WindowHeight = ConfigINI.Get_Int("Video", "WindowHeight", Options.WindowHeight);
		Options.VSync = ConfigINI.Get_Bool("Video", "VSync", Options.VSync);
		Options.Renderer = ConfigINI.Get_Int("Video", "Renderer", Options.Renderer);
		Options.HdrOutput = std::clamp(ConfigINI.Get_Int("Video", "HdrOutput", Options.HdrOutput), 0, 2);
		Options.HdrPaperWhite = std::clamp(ConfigINI.Get_Int("Video", "HdrPaperWhite", Options.HdrPaperWhite), 0, 1000);
		Options.HdrPeakBrightness = std::clamp(ConfigINI.Get_Int("Video", "HdrPeakBrightness", Options.HdrPeakBrightness), -1, 10000);

		/*
		 * The command line asks for a window regardless of what the settings say.
		 */
		if (!WindowedMode) {
			WindowedMode = !Options.Fullscreen;
		}

		Keyboard = new KeyboardClass();

		/*
		**	If there is not enough disk space free, don't allow the product to run.
		*/
		if (Disk_Space_Available() < INIT_FREE_DISK_SPACE) {
			wsprintf (buffer, Fetch_String(TXT_CRITICALLY_LOW), (INIT_FREE_DISK_SPACE) / (1024 * 1024));
			int reply = MessageBox(NULL, buffer, Fetch_String(TXT_SHORT_TITLE), MB_ICONQUESTION|MB_YESNO);
			if (reply == IDNO) {
				OleUninitialize();
				return(EXIT_FAILURE);
			}
		}

		if (Session.ShowInternetDebug) {
			Options.ScreenWidth = 640;
			Options.ScreenHeight = 400;
		}

		if (Options.ScreenWidth == -1 || Options.ScreenHeight == -1) {
			Options.ScreenWidth = 640;
			Options.ScreenHeight = 480;
		}

		VisibleRect = Rect(0, 0, Options.ScreenWidth, Options.ScreenHeight);
		VideoModeWidth = Options.ScreenWidth;
		VideoModeHeight = Options.ScreenHeight;

		// A background test run is told so by its launch file before the window and the audio device exist.
		Spawner_Read_Background();

		Create_Main_Window(instance, command_show, Options.ScreenWidth, Options.ScreenHeight);

		Exception_Run_Post_Window_Test();

		// A background test run opens no audio device at all: the game then runs as it does on a
		// machine with none (no sound, movies on their own timer), and the simulation does not read audio.
		if (!Spawner_Background()) {
			AudioEngine::Init(false);
			Audio.Init(MainWindow, 16, 0, 22050);
			Spatial.Init();
		} else {
			DebugString("Background mode: audio device not opened\n");
			if (Spawner_Audio_Log()) {
				AudioEngine::Init(true);
				Spatial.Init(true);
			}
		}

		int drawablewidth = 0;
		int drawableheight = 0;
		int refreshrate = Win_Window_Refresh_Rate(MainWindow);
		NativeWindow nativewindow = Win_Native_Window(MainWindow);
		if (!Win_Window_Drawable_Size(MainWindow, drawablewidth, drawableheight)
			|| !Video_Init(nativewindow, drawablewidth, drawableheight, refreshrate)) {
			MessageBox(MainWindow,
				Video_Gpu_World_Start_Failed()
					? "The game needs a graphics card and driver that can run its GPU renderer (Direct3D 11 or newer with instancing), and the GPU world view failed to start. Update the graphics driver and start the game again. Details are in the Debug folder's log."
					: Fetch_String(TXT_VIDEO_ERROR),
				Fetch_String(TXT_SHORT_TITLE), MB_ICONWARNING);
			exit(EXIT_FAILURE);
		}
		Discord_Presence("Starting up", nullptr);

		VisibleSurface = DSurface::Create_Primary();
		if (VisibleSurface == NULL) {
			MessageBox(MainWindow, Fetch_String(TXT_VIDEO_ERROR), Fetch_String(TXT_SHORT_TITLE), MB_ICONWARNING);
			exit(EXIT_FAILURE);
		}

		do {
			Windows_Message_Handler();
		}
		while (!GameInFocus);

		VisibleSurface->Fill(0);

		Rect sidebar_rect(0,0,Hud_Side_Width(),VisibleRect.Height);
		Rect tile_rect(0,0,VisibleRect.Width-sidebar_rect.Width, sidebar_rect.Height);
		Rect composite_rect(0,0,VisibleRect.Width-sidebar_rect.Width, sidebar_rect.Height);

		Allocate_Surfaces(VisibleRect, composite_rect, tile_rect, sidebar_rect, false);
		LogicalSurface = HiddenSurface;
		Update_Visible_Surface(HiddenSurface);

		DepthBuffer = new ZBuffer(TacticalRect);
		DepthBuffer->Set_Scroll(ZBUFFER_MAX);

		AlphaBuffer = new ABuffer(TacticalRect);

		MouseCursor = new WWMouseClass(MainWindow);
		MouseCursor->Capture_Mouse();

		/*
		**	Check for forced intro movie run disabling. Default to false for instant startup.
		*/
		if (!Special.IsFromInstall && !Spawner_Is_Requested()) {
			Special.IsFromInstall = ConfigINI.Get_Bool("Intro", "PlayIntro", false);
		}

		/*
		**	Regardless of whether we should run it or not, here we're
		**	gonna change it to say "no" in the future.
		*/
		if (Special.IsFromInstall == true && !Spawner_Is_Requested()) {
			ConfigINI.Put_Bool("Intro", "PlayIntro", false);

			// Left closed, so that saving opens it for writing itself.
			cfile->Close();
			ConfigINI.Save_Host_Preserving_Directives(*cfile, false);
		}

		cfile->Close();
		delete cfile;

		DebugString("Main_Game\n");
		ClipCapture_On_Startup();

		Main_Game(argc, argv);
		UpdateService::Instance().Shutdown();
		ClipCapture_Shutdown(3000);
		ModeMaps::Stop_Worker();
		Discord_Shutdown();
		P2P::Finish_Port_Mappers(500);

		HiddenSurface->Fill(0);
		Update_Visible_Surface(HiddenSurface);

		/*
		**	Flag that this is a clean shutdown (not killed with Ctrl-Alt-Del)
		*/
		ReadyToQuit = 1;

		Chat_Speech_Shutdown();
		Spatial.Shutdown();
		Audio.End();
		AudioEngine::Shutdown();

		/*
		**	Post a message to our message handler to tell it to clean up.
		*/
		PostMessage(MainWindow, WM_DESTROY, 0, 0);

		/*
		**	Wait until the message handler has dealt with the message
		*/
		do
		{
			Windows_Message_Handler();
		}while (ReadyToQuit == 1);

		error_code = EXIT_SUCCESS;

	} else {

		/*
		 * A startup this early has no window of its own, and may have been given no console
		 * either, so a directory the game cannot use is reported where it will be seen.
		 */
		if (*Game_Directory_Error() != '\0') {
			MessageBox(NULL, Game_Directory_Error(), Fetch_String(TXT_SHORT_TITLE), MB_ICONEXCLAMATION|MB_OK);
		}

		// The help and the invalid option message are of no use if the console closes with
		// the process a moment later.
		Debug_Console_Hold();
	}

	OleUninitialize();

	return(error_code);
}

/***********************************************************************************************
 * Prog_End -- Cleans up library systems in prep for game exit.                                *
 *                                                                                             *
 *    This routine should be called before the game terminates. It handles cleaning up         *
 *    library systems so that a graceful return to the host operating system is achieved.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/20/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void __cdecl Prog_End(void)
{
	UpdateService::Instance().Shutdown();
	ClipCapture_Shutdown(3000);
	ModeMaps::Stop_Worker();
	int i;

	GameActive = false;

	Session.Free_Scenario_Descriptions();

	UIControls.Release_Color_Scheme_References();
	while (ColorSchemes.Count()) {
		delete ColorSchemes[0];
	}
	ColorSchemes.Clear();

	TutorialText.Clear();
	TrigSound::Clear();
	TemplatedText::Clear();

	Delete_All_Objects();

	while (Movies.Count()) {
		free((void *)Movies[0]);
		Movies.Delete_Index(0);
	}
	Movies.Clear();

	for (i = 0; i < AllCommands.Count(); i++) {
		delete AllCommands[i];
	}
	AllCommands.Clear();

	Theme.Free_Themes();

	if (RuleINI != NULL) {
		delete RuleINI;
		RuleINI = NULL;
	}
	AIINI.Clear();
	ArtINI.Clear();
	FSRuleINI.Clear();
	FSAIINI.Clear();
	EditorINI.Clear();
	ConfigINI.Clear();
	ConfigINI.Clear();

	SpotLightClass::Clear_All();
	IonBlastClass::Clear_All();

	if (MouseCursor) {
		delete MouseCursor;
		MouseCursor = NULL;
	}

	Map.Free_Cells();
	Map.Clear_Radar();

	Reset_Surfaces();

	if (DepthBuffer != NULL) {
		delete DepthBuffer;
		DepthBuffer = NULL;
	}
	if (AlphaBuffer != NULL) {
		delete AlphaBuffer;
		AlphaBuffer = NULL;
	}

	if (Metal12FontPtr != NULL) {
		delete Metal12FontPtr;
		Metal12FontPtr = NULL;
	}
	if (MapFontPtr != NULL) {
		delete MapFontPtr;
		MapFontPtr = NULL;
	}
	if (Font6Ptr != NULL) {
		delete Font6Ptr;
		Font6Ptr = NULL;
	}
	if (EditorFont != NULL) {
		delete EditorFont;
		EditorFont = NULL;
	}
	if (Font8Ptr != NULL) {
		delete Font8Ptr;
		Font8Ptr = NULL;
	}
	if (GradFont6Ptr != NULL) {
		delete GradFont6Ptr;
		GradFont6Ptr = NULL;
	}

	if (TerrainDrawer != NULL) {
		delete TerrainDrawer;
		TerrainDrawer = NULL;
	}
	if (AnimDrawer != NULL) {
		delete AnimDrawer;
		AnimDrawer = NULL;
	}
	if (NormalDrawer != NULL) {
		delete NormalDrawer;
		NormalDrawer = NULL;
	}
	if (TiberiumDrawer != NULL && TiberiumDrawer != VoxelDrawer) {
		delete TiberiumDrawer;
	}
	TiberiumDrawer = NULL;
	if (VoxelDrawer != NULL) {
		delete VoxelDrawer;
		VoxelDrawer = NULL;
	}
	if (MouseDrawer != NULL) {
		delete MouseDrawer;
		MouseDrawer = NULL;
	}
	if (SidebarDrawer != NULL) {
		delete SidebarDrawer;
		SidebarDrawer = NULL;
	}
	if (CameoDrawer != NULL) {
		delete CameoDrawer;
		CameoDrawer = NULL;
	}
	if (EightBitDrawer != NULL) {
		delete EightBitDrawer;
		EightBitDrawer = NULL;
	}
	if (EightBitSurface != NULL) {
		delete EightBitSurface;
		EightBitSurface = NULL;
	}

	if (CloakingSurface != NULL) {
		delete (Surface *)CloakingSurface;
		CloakingSurface = NULL;
	}

	if (BuildingTypeClass::BuildingZShape != NULL) {
		delete (void *)BuildingTypeClass::BuildingZShape;
		BuildingTypeClass::BuildingZShape = NULL;
	}

	Map.Shutdown();

	for (i = 0; i < TileDrawers.Count(); i++) {
		delete TileDrawers[i];
	}
	TileDrawers.Clear();

	if (TheaterData) {
		delete TheaterData;
		TheaterData = NULL;
	}
	if (TheaterDat) {
		delete TheaterDat;
		TheaterDat = NULL;
	}
	if (IsometricTheaterData) {
		delete IsometricTheaterData;
		IsometricTheaterData = NULL;
	}
	for (MFCD * & mix : BaseTheaterMix) {
		delete mix;
		mix = NULL;
	}

	if (IsometricTileTypeClass::CellShadowShapes != NULL) {
		delete IsometricTileTypeClass::CellShadowShapes;
		IsometricTileTypeClass::CellShadowShapes = NULL;
	}

	if (SlopeZShapes[0] != NULL) {
		delete (ShapeSet *)SlopeZShapes[0];
		SlopeZShapes[0] = NULL;
	}
	if (SlopeZShapes[1] != NULL) {
		delete (ShapeSet *)SlopeZShapes[1];
		SlopeZShapes[1] = NULL;
	}
	if (SlopeZShapes[2] != NULL) {
		delete (ShapeSet *)SlopeZShapes[2];
		SlopeZShapes[2] = NULL;
	}
	if (SlopeZShapes[3] != NULL) {
		delete (ShapeSet *)SlopeZShapes[3];
		SlopeZShapes[3] = NULL;
	}

	if (PreviewSurface != NULL) {
		delete PreviewSurface;
		PreviewSurface = NULL;
	}

	CutscenePack::Service::Instance().Shutdown();
	CutscenePath::Unmount_External_Movies();
	if (MoviesMix != NULL) {
		delete MoviesMix;
		MoviesMix = NULL;
	}
	while (MoviesMixLocal.Count() > 0) {
		delete MoviesMixLocal[0];
		MoviesMixLocal.Delete_Index(0);
	}
	if (ScoresMix != NULL) {
		delete ScoresMix;
		ScoresMix = NULL;
	}
	if (Scores01Mix != NULL) {
		delete Scores01Mix;
		Scores01Mix = NULL;
	}
	if (MainMix != NULL) {
		delete MainMix;
		MainMix = NULL;
	}
	if (ConquerMix != NULL) {
		delete ConquerMix;
		ConquerMix = NULL;
	}

	while (ExpandSideMix.Count() > 0) {
		delete ExpandSideMix[0];
		ExpandSideMix.Delete_Index(0);
	}
	while (ExpandSpeechMix.Count() > 0) {
		delete ExpandSpeechMix[0];
		ExpandSpeechMix.Delete_Index(0);
	}
	while (ExpandMix.Count() > 0) {
		delete ExpandMix[0];
		ExpandMix.Delete_Index(0);
	}
	if (CacheMix != NULL) {
		delete CacheMix;
		CacheMix = NULL;
	}
	if (LocalMix != NULL) {
		delete LocalMix;
		LocalMix = NULL;
	}
	if (SpeechMix != NULL) {
		delete SpeechMix;
		SpeechMix = NULL;
	}
	if (SoundsMix != NULL) {
		delete SoundsMix;
		SoundsMix = NULL;
	}
	if (Sounds01Mix != NULL) {
		delete Sounds01Mix;
		Sounds01Mix = NULL;
	}
	if (MapsMix != NULL) {
		delete MapsMix;
		MapsMix = NULL;
	}
	while (MapsMixLocal.Count() > 0) {
		delete MapsMixLocal[0];
		MapsMixLocal.Delete_Index(0);
	}
	if (MultiMix != NULL) {
		delete MultiMix;
		MultiMix = NULL;
	}
	if (SideCMix != NULL) {
		delete SideCMix;
		SideCMix = NULL;
	}
	if (SideNCMix != NULL) {
		delete SideNCMix;
		SideNCMix = NULL;
	}
	if (SideCDMix != NULL) {
		delete SideCDMix;
		SideCDMix = NULL;
	}
	if (GameMix != NULL) {
		delete GameMix;
		GameMix = NULL;
	}

	if (TacticalMap != NULL) {
		delete TacticalMap;
		TacticalMap = NULL;
	}

	delete [] static_cast<char *>(SpeechBuffer[0]);
	SpeechBuffer[0] = NULL;

	Free_Vocs();

	CDFileClass::Clear_Search_Drives();

	if (Keyboard != NULL) {
		delete Keyboard;
		Keyboard = NULL;
	}

	Shutdown_Network();

	if (UnkBuffer != NULL) {
		delete UnkBuffer;
		UnkBuffer = NULL;
	}

	if (Rule != NULL) {
		delete Rule;
		Rule = NULL;
	}

	if (Scen != NULL) {
		delete Scen;
		Scen = NULL;
	}

	for (i = 0; i < RegisteredClasses.Count(); i++) {
		CoRevokeClassObject((DWORD)RegisteredClasses[i]);
	}
	RegisteredClasses.Clear();
	ClassList::Clear();

	if (LanguageResources) {
		FreeLibrary(LanguageResources);
	}

	if (AutoPlayMutex != NULL) {
		CloseHandle(AutoPlayMutex);
		AutoPlayMutex = NULL;
	}
	if (AppMutex != NULL) {
		CloseHandle(AppMutex);
		AppMutex = NULL;
	}

#ifdef STEVES_NEW_CATCHER
	_CrtDumpMemoryLeaks();
#endif
}

/***********************************************************************************************
 * Emergency_Exit -- Function to call when we want to exit unexpectedly.                       *
 *                   Use this function instead of exit(n) so everything is properly cleaned up.*
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Code to return to the OS                                                          *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    3/13/97 1:32AM ST : Created                                                              *
 *=============================================================================================*/
void Emergency_Exit(void)
{
	// The message-only worker has no game window procedure to acknowledge WM_DESTROY.
	if (ModeMaps::Is_Worker()) ExitProcess(EXIT_FAILURE);
	UpdateService::Instance().Shutdown();
	ClipCapture_Shutdown(3000);
	Discord_Shutdown();
	Chat_Speech_Shutdown();
	Spatial.Shutdown();
	Audio.End();

	ReadyToQuit = 1;

	/*
	**	Post a message to our message handler to tell it to clean up.
	*/
	PostMessage(MainWindow, WM_DESTROY, 0, 0);

	while (MainWindow) {
		Windows_Message_Handler();
		if (ReadyToQuit != 1) {
			break;
		}
	}

	OleUninitialize();

	if (MouseCursor) {
		MouseCursor->Release_Mouse();
		delete MouseCursor;
	}
	MouseCursor = NULL;

	PostQuitMessage(EXIT_SUCCESS);

	Shutdown_Network();

	Prog_End();
}
