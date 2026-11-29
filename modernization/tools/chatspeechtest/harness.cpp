// Runs the real code/chatspeech.cpp outside the game (32-bit, like Game.exe) with the engine's other
// symbols stubbed. Speech volume is 0, so Piper and Windows voices run their full paths silently.
#include "always.h"

#include "accessoptions.h"
#include "chatspeech.h"

#include <windows.h>
#include <tlhelp32.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

AccessOptionsType AccessOptions;
bool GameInFocus = true;

bool Is_Speaking(void) { return(false); }
bool Movie_Is_Playing(void) { return(false); }

void __cdecl DebugString(char const * format, ...)
{
	va_list args;
	va_start(args, format);
	std::printf("  [log] ");
	std::vprintf(format, args);
	va_end(args);
	std::fflush(stdout);
}

static int Piper_Processes(void)
{
	int count = 0;
	HANDLE const snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	PROCESSENTRY32W entry = {sizeof(entry)};
	if (Process32FirstW(snap, &entry)) {
		do {
			if (_wcsicmp(entry.szExeFile, L"piper.exe") == 0) count++;
		} while (Process32NextW(snap, &entry));
	}
	CloseHandle(snap);
	return(count);
}

// harness [--engine auto|piper|windows] [--voice NAME] [--lang xx] [--all] [--pitch N] [--rate N] [--seconds N] [--lines N]
int main(int argc, char ** argv)
{
	int seconds = 8;
	int lines = 1;
	AccessOptions.ChatSpeechVolume = 0;
	for (int at = 1; at < argc; at++) {
		std::string const arg = argv[at];
		std::string const next = at + 1 < argc ? argv[at + 1] : "";
		if (arg == "--engine") { AccessOptions.ChatEngine = next == "piper" ? ACCESS_CHAT_ENGINE_PIPER : (next == "windows" ? ACCESS_CHAT_ENGINE_WINDOWS : ACCESS_CHAT_ENGINE_AUTOMATIC); at++; }
		else if (arg == "--voice") { std::snprintf(AccessOptions.ChatVoice, sizeof(AccessOptions.ChatVoice), "%s", next.c_str()); at++; }
		else if (arg == "--lang") { std::snprintf(AccessOptions.CaptionLanguage, sizeof(AccessOptions.CaptionLanguage), "%s", next.c_str()); at++; }
		else if (arg == "--all") { AccessOptions.ChatVoiceAllLanguages = true; }
		else if (arg == "--pitch") { AccessOptions.ChatSpeechPitch = std::atoi(next.c_str()); at++; }
		else if (arg == "--rate") { AccessOptions.ChatSpeechRate = std::atoi(next.c_str()); at++; }
		else if (arg == "--seconds") { seconds = std::atoi(next.c_str()); at++; }
		else if (arg == "--lines") { lines = std::atoi(next.c_str()); at++; }
	}

	int count = Chat_Speech_Voice_Count();
	for (int wait = 0; count < 0 && wait < 100; wait++) {
		Sleep(100);
		Chat_Speech_Service();
		count = Chat_Speech_Voice_Count();
	}
	std::printf("voices: %d\n", count);
	for (int index = 0; index < count; index++) {
		std::printf("  %-12s | %-62s | %s\n", Chat_Speech_Voice_Name(index), Chat_Speech_Voice_Label(index), Chat_Speech_Voice_Listed(index) ? "listed" : "hidden");
	}
	bool can_pitch = false;
	char const * resolved = Chat_Speech_Resolved(&can_pitch);
	std::printf("settings resolve to: \"%s\" (pitch %s), language name %s, Piper present %d\n", resolved, can_pitch ? "yes" : "no", Chat_Speech_Language_Name(), (int)Chat_Speech_Piper_Present());

	for (int line = 0; line < lines; line++) {
		Chat_Speech_Test();
		for (int tick = 0; tick < seconds * 10; tick++) {
			Sleep(100);
			Chat_Speech_Service();
			if (tick == 20) std::printf("  piper.exe processes running: %d\n", Piper_Processes());
		}
	}
	Chat_Speech_Shutdown();
	std::printf("after shutdown, piper.exe processes: %d\n", Piper_Processes());
	return(0);
}
