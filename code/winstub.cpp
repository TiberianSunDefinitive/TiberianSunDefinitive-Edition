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

/* $Header: /CounterStrike/WINSTUB.CPP 3     3/13/97 2:06p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : WINSTUB.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Steve Tall                                                   *
 *                                                                                             *
 *                   Start Date : 10/04/95                                                     *
 *                                                                                             *
 *                  Last Update : October 4th 1995 [ST]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Overview:                                                                                   *
 *   This file contains stubs for undefined externals when linked under Watcom for Win 95      *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 *                                                                                             *
 * Functions:                                                                                  *
 *   Assert_Failure -- display the line and source file where a failed assert occurred         *
 *   Check_For_Focus_Loss -- check for the end of the focus loss                               *
 *   Create_Main_Window -- opens the MainWindow for C&C                                        *
 *   Focus_Loss -- this function is called when a library function detects focus loss          *
 *   Memory_Error_Handler -- Handle a possibly fatal failure to allocate memory                *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "winstub.h"
#include "buildid.h"
#include "gamedirs.h"
#include "savestamps.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_tooltip.h"
#include "announceduckgame.h"
#include "bgfxhooks.h"
#include "ccfile.h"
#include "cctooltip.h"
#include "cliprecorder.h"
#include "convert.h"
#include "dbgprint.h"
#include "draw.h"
#include "dsaudio.h"
#include "dsurface.h"
#include "except.h"
#include "gadget.h"
#include "gamewindow.h"
#include "globals.h"
#include "goptions.h"
#include "hud.h"
#include "fpscamera.h"
#include "imagefallback.h"
#include "liveplay.h"
#include "misc.h"
#include "movie.h"
#include "msgroute.h"
#include "overlayhost.h"
#include "nativewindow.hh"
#include "pcx.h"
#include "pngsurface.h"
#include "queue.h"
#include "resource.h"
#include "session.h"
#include "shellscreen.h"
#include "spatialaudio.h"
#include "theme.h"
#include "video.h"
#include "vox.h"
#include "win.h"
#include "wincursor.h"
#include "windlg.h"
#include "winfix.h"
#include "wsproto.h"
#include "wwmouse.h"
#include "mainopt.h"
#include "conquer.h"
#include "opents_version.h"
#include "spawner.h"
#include "keyhold.h"

#include <algorithm>
#include <commctrl.h>

int		ShowCommand;
HWND	MainWindow;
HWND	UnusedWindow;

HINSTANCE	ProgramInstance;
bool _MouseCaptured;


//void output(short,short)
//{}

/*
 * Taken from later Windows SDK after what is shipped in VS6
 */

#ifndef WM_MOUSEWHEEL
#define WM_MOUSEWHEEL (WM_MOUSELAST+1)  /// message that will be supported
#endif

#ifndef GET_WHEEL_DELTA_WPARAM
#define GET_WHEEL_DELTA_WPARAM(wParam)  ((short)HIWORD(wParam))
#endif
///////////////////////////////////////////////////////////

//unsigned long CCFocusMessage = WM_USER+50;	//Private message for receiving application focus
extern	void VQA_PauseAudio(void);
extern	void VQA_ResumeAudio(void);


/***********************************************************************************************
 * Focus_Loss -- this function is called when a library function detects focus loss            *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    2/1/96 2:10PM ST : Created                                                               *
 *=============================================================================================*/

static bool _AudioSuspendedOnFocusLoss = false;
static HMONITOR _LastMoveMonitor = NULL;

static void Suspend_Focus_Audio(void)
{
	Audio_Keep_Unfocused(false);
	Pause_Ingame_Movie(true);
	Theme.Suspend();
	// The line being spoken is cut off with every other sample; it is spoken again on return.
	Speech_Focus_Lost();
	if (Audio_Available()) Audio.Stop_Primary_Sound_Buffer();
	// Call_Back stops the world sounds only if it runs again unfocused, and a solo game's main loop parks
	// before it whenever the loss arrives in the last input poll of a frame wait.
	Spatial.Suspend();
	// The announcer line is cut with the rest, so nothing stays ducked for it when the game comes back.
	Announce_Duck_Reset();
	_AudioSuspendedOnFocusLoss = true;
}


void Focus_Overlay_Left(void)
{
	if (!GameInFocus && Audio_Kept_Unfocused()) {
		DebugString("Overlay: Discord overlay gone with the game in the background, suspending the sound\n");
		Suspend_Focus_Audio();
	}
}


void Focus_Loss(void)
{
	DebugString("Focus_Loss()\n");
	ScreenCapture_Cancel_Area_Select();
	FpsCamera::On_Focus_Loss();
	ClipCapture_On_Focus_Change(false);
	if (GameActive && MouseCursor != NULL) {
		Map.Abort_Drag_Select();
	}
	GadgetClass::Clear_Stuck();
	Hud_Wheel_Focus_Lost();
	if (Keyboard != NULL) {
		Keyboard->Clear_Buffer();
	}
	Shell_Clear_Chars();
	if (!Overlay_Foreground_Is_Discord()) {
		Suspend_Focus_Audio();
	} else {
		_AudioSuspendedOnFocusLoss = false;
		Audio_Keep_Unfocused(true);
	}
	if (MouseCursor) {
		bool const held_for_overlay = Overlay_Focus_Lost();
		_MouseCaptured = MouseCursor->Is_Captured() || held_for_overlay;
		DebugString("Focus_Loss(): _MouseCaptured = %s\n", _MouseCaptured ? "true" : "false");
		MouseCursor->Release_Mouse();
	}
	if (!Spawner_Background()) {
		ClipCursor(NULL);
		if (GetCapture() == MainWindow) {
			ReleaseCapture();
		}
	}
}


/// <summary>
/// Restores the game when it regains the input focus.
/// This routine is the counterpart to Focus_Loss. It starts the sound and the music
/// back up, recaptures the mouse if it was captured when focus was lost, and flags the
/// whole screen for redraw.
/// </summary>
void Focus_Restore(void)
{
	DebugString("Focus_Restore()\n");
	ClipCapture_On_Focus_Change(true);
	Overlay_Focus_Restored();
	Audio_Keep_Unfocused(false);
	if (_AudioSuspendedOnFocusLoss) {
		_AudioSuspendedOnFocusLoss = false;
		if (Audio_Available()) Audio.Start_Primary_Sound_Buffer(TRUE);
		Theme.Resume();
		Pause_Ingame_Movie(false);
		Speech_Focus_Restored();
	}
	DebugString("Focus_Restore(): _MouseCaptured = %s\n", _MouseCaptured ? "true" : "false");
	if (MouseCursor && _MouseCaptured == true && !Debug_Map) {
		MouseCursor->Capture_Mouse();
	}
	Heal_Dialog_Controls();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	InvalidateRect(MainWindow, 0, 0);
	if (WS_Top_Window()) {
		SetActiveWindow(WS_Top_Window());
		SetFocus(WS_Top_Window());
	}
}


extern bool InMovie;

/// <summary>
/// Handles the Windows messages sent to the main game window.
/// This is the window procedure registered for the main window. It offers each
/// message to the network transport, the map and the keyboard handlers, deals with
/// the messages the game must react to itself -- focus changes, painting, tray
/// locking and shutdown -- and passes everything else back to Windows.
/// </summary>
/// <returns>Returns with the result Windows expects for the message handled.</returns>
LRESULT CALLBACK /*_export*/ Windows_Procedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	/*
	 * A background test run (SPAWN.INI [Benchmark] Background=yes) takes no real input, does not follow
	 * activation, display or size changes, and leaves when it is closed.
	 */
	if (Spawner_Background()) {
		switch (message) {
			case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_DEADCHAR: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
			case WM_SYSCHAR: case WM_SYSDEADCHAR: case WM_UNICHAR: case WM_IME_CHAR: case WM_HOTKEY:
			case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
			case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK: case WM_MBUTTONDOWN:
			case WM_MBUTTONUP: case WM_MBUTTONDBLCLK: case WM_XBUTTONDOWN: case WM_XBUTTONUP:
			case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: case WM_INPUT: case WM_TOUCH: case WM_POINTERDOWN:
			case WM_POINTERUPDATE: case WM_POINTERUP: case WM_MOUSEACTIVATE: case WM_NCHITTEST:
				return(message == WM_MOUSEACTIVATE ? MA_NOACTIVATE : (message == WM_NCHITTEST ? HTTRANSPARENT : 0));

			case WM_ACTIVATEAPP: case WM_ACTIVATE: case WM_SETFOCUS: case WM_KILLFOCUS: case WM_NCACTIVATE:
				GameInFocus = true;
				return(message == WM_NCACTIVATE ? TRUE : 0);

			case WM_SIZE:
				// The drawable size still follows the window; no mode, rate or mouse-area change does.
				if (wParam != SIZE_MINIMIZED && hwnd == MainWindow) {
					Video_On_Resize(LOWORD(lParam), HIWORD(lParam));
				}
				return(0);

			case WM_DISPLAYCHANGE: case WM_DPICHANGED: case WM_MOVE:
				return(0);

			case WM_MOVING: case WM_SIZING:
				return(TRUE);

			case WM_CLOSE:
				Spawner_Background_Request_Quit();
				return(0);

			case WM_SYSCOMMAND:
				if ((wParam & 0xFFF0) == SC_CLOSE) {
					Spawner_Background_Request_Quit();
					return(0);
				}
				if ((wParam & 0xFFF0) == SC_MINIMIZE || (wParam & 0xFFF0) == SC_MAXIMIZE || (wParam & 0xFFF0) == SC_MOVE
					|| (wParam & 0xFFF0) == SC_SIZE || (wParam & 0xFFF0) == SC_KEYMENU || (wParam & 0xFFF0) == SC_RESTORE) {
					return(0);
				}
				break;
		}
	}

	Overlay_Note_Message(message);

	/*
	 * The frame may be drawn scaled, so a click has to be matched against where the
	 * player sees the controls rather than where Windows finds them.
	 */
	{
		LPARAM translated_lparam;
		if (Route_Mouse_Message(hwnd, message, wParam, lParam, &translated_lparam)) {
			return(0);
		}
		lParam = translated_lparam;
	}

	if (ScreenCapture_Handle_Window_Message(hwnd, message, static_cast<uintptr_t>(wParam), static_cast<intptr_t>(lParam))) {
		return(0);
	}

	int	low_param = LOWORD(wParam);

	/*
	**	Pass on any messages intended for the winsock message handler.
	*/
	if ( PacketTransport ) {
		if ( message == (UINT) PacketTransport->Protocol_Event_Message() ) {
			if ( PacketTransport->Message_Handler (hwnd, message, wParam, lParam) ){
				return( DefWindowProcW (hwnd, message, wParam, lParam) );
			}else{
				return(0);
			}
		}
	}

	Map.Message_Handler(hwnd, message, wParam, lParam);

	if (MainWindow) {
		GetMenu(MainWindow);
	}

	switch ( message ) {
		// Raised on request so that crash reporting can be exercised from inside window
		// procedure dispatch, which the operating system unwinds differently from a call.
		case WM_EXCEPTION_TEST:
			Exception_Wndproc_Test_Fault();
			return(0);

		// An Alt+letter hotkey has already been read from WM_SYSKEYDOWN; passed on, the window
		// (which has no menu) would answer the character with the system's error sound.
		case WM_SYSCHAR:
			if (GameActive && wParam != ' ') {
				return(0);
			}
			break;

		case WM_CHAR:
			if (GameInFocus && !Spawner_Frame_Checksum() && !Overlay_Is_Active()) {
				if (Shell_Takes_Input()) {
					Shell_Push_Char((wchar_t)wParam);
					return(0);
				}
				if (LivePlay::Search_Focused()) {
					LivePlay::Search_Char((wchar_t)wParam);
					return(0);
				}
			}
			break;

//		case WM_SYSKEYDOWN:
//			Mono_Printf("wparam=%08X lparam=%08X\n", (long)wParam, (long)lParam);
			// fall through

//		case WM_MOUSEMOVE:
//		case WM_KEYDOWN:
//		case WM_SYSKEYUP:
//		case WM_KEYUP:
//		case WM_LBUTTONDOWN:
//		case WM_LBUTTONUP:
//		case WM_LBUTTONDBLCLK:
//		case WM_MBUTTONDOWN:
//		case WM_MBUTTONUP:
//		case WM_MBUTTONDBLCLK:
//		case WM_RBUTTONDOWN:
//		case WM_RBUTTONUP:
//		case WM_RBUTTONDBLCLK:
//	 		Keyboard->Message_Handler(hwnd, message, wParam, lParam);
//			return(0);

		case WM_SHOWWINDOW:
			return(0);

		case WM_PAINT:
			Game_Window_On_Paint(GameInFocus == true || WindowedMode == true);
			ValidateRect(hwnd, NULL);
			break;

		case WM_ERASEBKGND:
			return(1);

		case WM_SETCURSOR:
			if (LOWORD(lParam) == HTCLIENT && Win_Cursor_Handle_Set_Cursor()) {
				return(TRUE);
			}
			break;

		case WM_SIZE:
			if (wParam == SIZE_MINIMIZED) {
				ClipCapture_On_Minimized(true);
			} else {
				ClipCapture_On_Minimized(false);
				if (hwnd == MainWindow) {
					_LastMoveMonitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
				}
				Video_On_Resize(LOWORD(lParam), HIWORD(lParam));
				Video_Set_Refresh_Rate(Win_Window_Refresh_Rate(hwnd));
				if (MouseCursor != NULL) {
					((WWMouseClass *)MouseCursor)->Calc_Confining_Rect();
				}
			}
			break;

		case WM_DISPLAYCHANGE:
			_LastMoveMonitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
			Video_Set_Refresh_Rate(Win_Window_Refresh_Rate(hwnd));
			g_bgfxHooks.Note_Display_Change();
			break;

		case WM_CLOSE:
			break;

		case WM_CREATE:
			ToolTips = new CCToolTip(hwnd);
			if (ToolTips) {
				ToolTips->Set_Timer_Delay(500);
			}
			break;

		case WM_MOVE:
			if (hwnd == MainWindow) {
				HMONITOR const monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
				if (monitor != _LastMoveMonitor) {
					_LastMoveMonitor = monitor;
					Video_Set_Refresh_Rate(Win_Window_Refresh_Rate(hwnd));
					g_bgfxHooks.Note_Display_Change();
				}
			}
			if (WindowedMode == true && MouseCursor != NULL) {
				((WWMouseClass *)MouseCursor)->Calc_Confining_Rect();
			}
			break;

			/*
			**	Windoze message says we have to shut down. Try and do it cleanly.
			*/
		case WM_DESTROY:
			if (ToolTips != NULL) {
				delete ToolTips;
				ToolTips = NULL;
			}
			MainWindow = 0;

			/*
			**	If we are shutting down gracefully than flag that the message loop has finished.
			**	If this is a forced shutdown (ReadyToQuit == 0) then try and close down everything
			**	before we exit.
			*/
			switch (ReadyToQuit) {
				default:
				case 1:
					ReadyToQuit = 2;
					break;

				case 0:
					break;

			}
			return(0);

		// The press that only brings the window back to the front is not a press on what lies under it.
		case WM_MOUSEACTIVATE:
			if (hwnd == MainWindow && !GameInFocus && LOWORD(lParam) == HTCLIENT) {
				return(MA_ACTIVATEANDEAT);
			}
			break;

		case WM_ACTIVATEAPP:
			if (hwnd == MainWindow && GameInFocus != (wParam != 0)) {
				GameInFocus = (wParam != 0);
				if (!GameInFocus) {
					Focus_Loss();
					DebugString("Focus lost\n");
				} else {
					g_bgfxHooks.Note_Display_Change();
					Focus_Restore();
					DebugString("Focus gained\n");
				}
			}
			return(0);

		case WM_CANCELMODE:
			if (hwnd == MainWindow && !Spawner_Background()) {
				ScreenCapture_Cancel_Area_Select();
				FpsCamera::Handle_Capture_Lost();
				if (GameActive && MouseCursor != NULL) {
					Map.Abort_Drag_Select();
				}
				GadgetClass::Clear_Stuck();
				Hud_Wheel_Focus_Lost();
				if (GetCapture() == MainWindow) {
					ReleaseCapture();
				}
			}
			break;

		case WM_RBUTTONUP:
			if (!Spawner_Frame_Checksum() && !Overlay_Is_Active()) {
				Game_Window_On_Right_Mouse_Up();
			}
			break;

		case WM_MOVING:
			return(On_WM_MOVING(hwnd, wParam, lParam));

		case WM_MOUSEWHEEL:
			if (GameInFocus && !Spawner_Frame_Checksum() && !Overlay_Is_Active()) {
				if (FpsCamera::Active()) {
					FpsCamera::Handle_Mouse_Message(WM_MOUSEWHEEL, 0, 0, GET_WHEEL_DELTA_WPARAM(wParam));
				} else {
					Game_Window_On_Mouse_Wheel(GET_WHEEL_DELTA_WPARAM(wParam));
				}
			}
			break;

		case WM_KEYHOLD_KEY:
			if (Shell_Takes_Input()) {
				unsigned const k = (unsigned)wParam;
				if (!Spawner_Frame_Checksum() && (!Overlay_Is_Active() || (k & WWKEY_RLS_BIT) != 0)) {
					Shell_Push_Key((unsigned short)k);
				}
				return(0);
			}
			KeyHold_Deliver((unsigned)wParam);
			return(0);

		case WM_SYSCOMMAND:
			// While the game holds the keyboard, F10, Alt and Alt+Space open no menu.
			if (KeyHold_Holds_Menu() && ((wParam & 0xFFF0) == SC_KEYMENU || (wParam & 0xFFF0) == SC_TASKLIST)) {
				return(0);
			}
			switch ( wParam ) {

				case SC_CLOSE:
					// A running game resigns rather than closing, and keeps its window: the exit
					// is played through the queue, and the game ends itself once it arrives.
					if (GameActive && PlayerPtr != NULL && !Session.Play) {
						Queue_Exit();
					}
					return(0);

				case SC_SCREENSAVE:
					/*
					**	Windoze is about to start the screen saver. If we just return without passing
					**	this message to DefWindowProc then the screen saver will not be allowed to start.
					*/
					return(0);
			}
			break;

	}

	/*
	**	Pass this message through to the keyboard handler. If the message
	**	was processed and requires no further action, then return with
	**	this information.
	*/
	if (Shell_Handle_Input_Message(hwnd, message, wParam, lParam)) {
		return(0);
	}
	if (Keyboard->Message_Handler(hwnd, message, wParam, lParam)) {
		return(0);
	}

	return(DefWindowProcW (hwnd, message, wParam, lParam));
}


NativeWindow Win_Native_Window(HWND window)
{
	return(NativeWindow{ NATIVE_WINDOW_DEFAULT, nullptr, window });
}


// Client dimensions are physical pixels because the process is per-monitor DPI aware.
bool Win_Window_Drawable_Size(HWND window, int & width, int & height)
{
	RECT client;
	if (window == NULL || !GetClientRect(window, &client)) {
		return(false);
	}

	width = client.right - client.left;
	height = client.bottom - client.top;
	return(width > 0 && height > 0);
}


int Win_Window_Refresh_Rate(HWND window)
{
	int refreshrate = 0;
	HDC dc = GetDC(window);

	if (dc != NULL) {
		refreshrate = GetDeviceCaps(dc, VREFRESH);
		ReleaseDC(window, dc);
	}

	return(refreshrate);
}


/// <summary>
/// Fetches the build number of this executable.
/// This routine is used by the network code to check that every machine joining a
/// game is running the same build.
/// </summary>
/// <returns>Returns with the packed project version this executable was built from.</returns>
unsigned int Build_Number(void)
{
	return(OPENTS_VERSION_PACKED);
}


/// <summary>
/// Fetches the identity every machine in a match must share: the release number and the newest
/// save format stamp, with the top bit set on 64-bit builds (see buildid.h).
/// </summary>
unsigned int Network_Build_Id(void)
{
	return(BuildId::Compose(Build_Number(), SaveStamps::Newest, sizeof(void *) == 8));
}


/***********************************************************************************************
 * Create_Main_Window -- opens the MainWindow for C&C                                          *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    instance -- handle to program instance                                            *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    10/10/95 4:08PM ST : Created                                                             *
 *=============================================================================================*/

#define CC_ICON		IDI_SUN
#define CC_CURSOR	IDC_CURSOR1

#define WINDOW_NAME		L"Tiberian Sun"


static std::wstring Widen_Window_Title(std::string const & text)
{
	if (text.empty()) return(std::wstring(WINDOW_NAME));
	int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
	UINT cp = CP_UTF8;
	if (len <= 0) {
		len = MultiByteToWideChar(CP_ACP, 0, text.c_str(), -1, nullptr, 0);
		cp = CP_ACP;
	}
	if (len <= 1) return(std::wstring(WINDOW_NAME));
	std::wstring out((size_t)len, L'\0');
	MultiByteToWideChar(cp, 0, text.c_str(), -1, &out[0], len);
	out.pop_back();
	return(out);
}


void Create_Main_Window ( HINSTANCE instance , int command_show , int width , int height )
{
	InitCommonControls();

	WNDCLASSW    	wndclass ;
	//
	// Register the window class
	//

	/*
	 * The dialog controls are hit tested through the main window, so its class has to
	 * report the double clicks they expect.
	 */
	wndclass.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS ;
	wndclass.lpfnWndProc   = Windows_Procedure ;
	wndclass.cbClsExtra    = 0 ;
	wndclass.cbWndExtra    = 0 ;
	wndclass.hInstance     = instance ;
	wndclass.hIcon         = LoadIconW (instance, MAKEINTRESOURCEW(CC_ICON)) ;
	wndclass.hCursor       = LoadCursorW(ProgramInstance, MAKEINTRESOURCEW(CC_CURSOR));
	wndclass.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
	wndclass.lpszMenuName  = NULL;	///WINDOW_NAME
	wndclass.lpszClassName = WINDOW_NAME;

	RegisterClassW (&wndclass) ;


	//
	// Create our main window
	//
	/*
	 * The dialogs paint themselves onto the game's surfaces rather than into their own
	 * windows, so clipping their regions out of the main window would leave holes where
	 * they sit.
	 */
	std::wstring const window_title = Widen_Window_Title(Deployment_Window_Title());

	if (WindowedMode || Spawner_Background()) {
		int clientwidth = (Options.WindowWidth > 0) ? Options.WindowWidth : width;
		int clientheight = (Options.WindowHeight > 0) ? Options.WindowHeight : height;

		// A background test run never takes the activation: no taskbar button, never topmost.
		MainWindow = CreateWindowExW (
								Spawner_Background() ? (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW) : 0,
								WINDOW_NAME,
								window_title.c_str(),
								WS_OVERLAPPEDWINDOW,
								0,
								0,
								0,
								0,
								NULL,
								NULL,
								instance,
								NULL );

		RECT rect;
		SetRect(&rect, 0, 0, clientwidth, clientheight);
		AdjustWindowRectEx(&rect, GetWindowLongW(MainWindow, GWL_STYLE), FALSE, GetWindowLongW(MainWindow, GWL_EXSTYLE));

		int windowwidth = rect.right - rect.left;
		int windowheight = rect.bottom - rect.top;
		int x = (GetSystemMetrics(SM_CXSCREEN) - windowwidth) / 2;
		int y = (GetSystemMetrics(SM_CYSCREEN) - windowheight) / 2;
		x = std::max(x, 0);
		y = std::max(y, 0);
		if (Spawner_Background()) {
			// Past the right edge of every monitor, outside the work area, so it can cover nothing.
			x = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) + 64;
			y = GetSystemMetrics(SM_YVIRTUALSCREEN);
		}

		MoveWindow(MainWindow, x, y, windowwidth, windowheight, 1);

	} else {
		/*
		 * The desktop keeps its own resolution and the window simply covers it. The
		 * frame is scaled to fit at presentation time.
		 */
		MainWindow = CreateWindowExW (
								0,
								WINDOW_NAME,
								window_title.c_str(),
								WS_POPUP,
								0,
								0,
								GetSystemMetrics(SM_CXSCREEN),
								GetSystemMetrics(SM_CYSCREEN),
								NULL,
								NULL,
								instance,
								NULL );
	}

	if (Spawner_Background()) {
		// Shown without activation, no focus, no global hotkey: a test run owns none of the owner's input.
		ShowWindow (MainWindow, SW_SHOWNOACTIVATE);
		ShowCommand = command_show;
		UpdateWindow (MainWindow);
		GameInFocus = true;
	} else {
		ShowWindow (MainWindow, SW_NORMAL);
		ShowCommand = command_show;
		UpdateWindow (MainWindow);
		SetFocus (MainWindow);

		RegisterHotKey(MainWindow, 1, MOD_ALT|MOD_CONTROL|MOD_SHIFT, VK_M);
	}

	SetCursor(LoadCursorW(ProgramInstance, MAKEINTRESOURCEW(CC_CURSOR)));
	Audio.Audio_Focus_Loss_Function = Focus_Loss;

	//Misc_Focus_Loss_Function = &Focus_Loss;
	//Misc_Focus_Restore_Function = &Focus_Restore;
	//Gbuffer_Focus_Loss_Function = &Focus_Loss;
}


/// <summary>
/// Loads a title screen picture and centers it on the surface.
/// This routine is used by the startup and scenario loading sequences to put some
/// artwork on the screen while the game gets itself ready. A paletted picture is
/// drawn through a converter built from the palette supplied.
/// </summary>
/// <param name="name">The name of the picture file to load.</param>
/// <param name="surface">The surface to draw the title screen upon.</param>
/// <param name="palette">The palette to load the picture's colors into.</param>
void Load_Title_Screen(char const * name, Surface * surface, PaletteClass * palette)
{
	if (name == NULL || surface == NULL) {
		return;
	}
	auto load_png = [](std::string_view png_name) -> Surface * {
		std::string const path(png_name);
		CCFileClass png_file(path.c_str());
		return(Read_PNG_Surface(png_file));
	};
	auto load_pcx = [palette](std::string_view pcx_name) -> Surface * {
		std::string const path(pcx_name);
		CCFileClass file(path.c_str());
		return(Read_PCX_File(file, palette));
	};
	Surface * load_buffer = ImageFallback::Resolve_Image(ImageFallback::CallerKind::TitleScreen, name, load_png, load_pcx);

	if (load_buffer) {
		Point2D point;
		int x = (surface->Get_Width() - load_buffer->Get_Width()) / 2;
		int y = (surface->Get_Height() - load_buffer->Get_Height()) / 2;
		if (palette && load_buffer->Bytes_Per_Pixel() == 1) {
			ConvertClass *drawer = new ConvertClass(*palette, *palette, *surface);
			Blit_Block(*surface, *drawer, *load_buffer, load_buffer->Get_Rect(), Point2D(x, y), surface->Get_Rect());
			delete drawer;
		} else {

			surface->Blit_From(surface->Get_Rect(), Rect(x, y, load_buffer->Get_Width(), load_buffer->Get_Height()), *load_buffer, load_buffer->Get_Rect(), load_buffer->Get_Rect());
		}
		delete load_buffer;
	}
}
