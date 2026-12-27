/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "chatspeech.h"

#include "accessoptions.h"
#include "dbgprint.h"
#include "spawner.h"
#include "house.h"
#include "movies.h"
#include "speechword.h"
#include "vox.h"
#include "win.h"

#include <windows.h>
#include <mmsystem.h>
#include <sapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>


namespace {

size_t const QUEUE_MAX = 4;				// A fifth line drops the oldest waiting one.
size_t const TEXT_MAX = 200;
DWORD const HEARTBEAT_MS = 500;			// Speech holds once the game loop has not serviced it for this long.
DWORD const PIPER_ANSWER_MS = 15000;
DWORD const PIPER_IDLE_MS = 120000;		// An unused Piper helper is closed after this long.
int const PIPER_FAILURES_MAX = 3;		// After this many failures in a row Piper is left alone until the game restarts.

wchar_t const SAPI_VOICES[] = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices";
wchar_t const ONECORE_VOICES[] = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices";

struct VoiceType {
	std::string Name;			// What SUN.INI stores: "Piper ljspeech", "Microsoft David Desktop".
	std::string Label;			// What the Voice row shows: "Piper: LJ Speech (English, US)".
	std::string Language;		// ISO 639-1, as in [Accessibility] CaptionLanguage.
	std::string Region;			// "US", "UK", "CA".
	std::string LanguageName;	// "English".
	bool Piper = false;
	bool OneCore = false;		// The newer Windows voice set, preferred over the SAPI 5 desktop voices.
	bool Natural = false;
	std::wstring Model;
	ISpObjectToken * Token = nullptr;
};

struct JobType {
	std::string Text;
	std::string Voice;
	std::string Language;
	int Engine = ACCESS_CHAT_ENGINE_AUTOMATIC;
	int Rate = 0;
	int Pitch = 0;
	int Volume = 80;
};

// The state both threads touch. It is never freed, because the worker can outlive static destruction at exit.
struct SharedType {
	std::mutex Lock;
	std::condition_variable Wake;
	std::deque<JobType> Queue;
	std::vector<std::string> Log;
	std::vector<VoiceType> Voices;		// Filled by the worker before Ready is set, then never changed.
	std::atomic<bool> Ready{false};
	std::atomic<bool> Hold{false};
	std::atomic<DWORD> Heartbeat{0};
	std::atomic<unsigned> Purges{0};
	std::atomic<bool> Stopping{false};
};

SharedType & Shared(void)
{
	static SharedType * shared = new SharedType;
	return(*shared);
}

// Game thread only.
bool Started = false;
HANDLE Thread = NULL;

// Worker thread only.
bool ComReady = false;
ISpVoice * Sapi = nullptr;
std::wstring PiperExe;
std::string UserRegion;				// Set before Ready, then read-only.
std::string LastAnnounced;

// The worker counts and the options page reads, so Automatic can be shown as it will resolve.
std::atomic<int> PiperFailures{0};

struct PiperType {
	HANDLE Process = NULL;
	HANDLE Job = NULL;
	HANDLE Input = NULL;
	HANDLE Output = NULL;
	std::wstring Model;
	int Rate = 0;
	std::string Pending;
	DWORD Used = 0;
};

PiperType Piper;


std::wstring Widen(std::string const & text, UINT codepage)
{
	if (text.empty()) return(std::wstring());
	int const size = MultiByteToWideChar(codepage, 0, text.data(), (int)text.size(), NULL, 0);
	std::wstring wide(size > 0 ? size : 0, L'\0');
	if (size > 0) MultiByteToWideChar(codepage, 0, text.data(), (int)text.size(), wide.data(), size);
	return(wide);
}


std::string Narrow(std::wstring const & text, UINT codepage)
{
	if (text.empty()) return(std::string());
	int const size = WideCharToMultiByte(codepage, 0, text.data(), (int)text.size(), NULL, 0, NULL, NULL);
	std::string narrow(size > 0 ? size : 0, '\0');
	if (size > 0) WideCharToMultiByte(codepage, 0, text.data(), (int)text.size(), narrow.data(), size, NULL, NULL);
	return(narrow);
}


std::string Json_Escape(std::string const & text)
{
	std::string out;
	for (char letter : text) {
		if (letter == '"' || letter == '\\') {
			out += '\\';
			out += letter;
		} else if ((unsigned char)letter >= 0x20) {
			out += letter;
		}
	}
	return(out);
}


void Log(std::string const & line)
{
	SharedType & shared = Shared();
	std::lock_guard<std::mutex> lock(shared.Lock);
	shared.Log.push_back(line);
}


bool Held(void)
{
	SharedType & shared = Shared();
	return(shared.Hold || GetTickCount() - shared.Heartbeat > HEARTBEAT_MS);
}


bool Interrupted(unsigned purges)
{
	SharedType & shared = Shared();
	return(shared.Stopping || shared.Purges != purges);
}


bool Is_Link(std::string const & word)
{
	std::string lower;
	for (char letter : word) lower += (char)std::tolower((unsigned char)letter);
	return(lower.find("://") != std::string::npos || lower.rfind("www.", 0) == 0);
}


// The text as it should be read: no control characters, a web address read as "link", runs of
// one letter cut to two and of one ASCII symbol to one, overlong words and numbers cut short,
// and no more than TEXT_MAX characters.
std::string Clean_Text(char const * text)
{
	std::string out;
	std::string word;
	auto flush = [&]() {
		if (word.empty()) return;
		if (!out.empty()) out += ' ';
		out += Is_Link(word) ? std::string("link") : Narrow(Speech_Limit_Word(Widen(word, CP_ACP)), CP_ACP);
		word.clear();
	};

	for (char const * at = text; *at != '\0'; at++) {
		unsigned char const letter = (unsigned char)*at;
		if (letter <= ' ' || letter == 0x7F) {
			flush();
			continue;
		}
		size_t const length = word.size();
		if (length >= 1 && (unsigned char)word[length - 1] == letter && !std::isdigit(letter)) {
			if (letter < 0x80 && !std::isalpha(letter)) continue;
			if (length >= 2 && (unsigned char)word[length - 2] == letter) continue;
		}
		word += (char)letter;
	}
	flush();

	if (out.size() > TEXT_MAX) {
		size_t const cut = out.rfind(' ', TEXT_MAX);
		out.resize(cut != std::string::npos && cut > TEXT_MAX / 2 ? cut : TEXT_MAX);
	}
	return(out);
}


std::wstring Game_Folder(void)
{
	wchar_t path[MAX_PATH] = {};
	DWORD const length = GetModuleFileNameW(NULL, path, MAX_PATH);
	if (length == 0 || length >= MAX_PATH) return(std::wstring());
	std::wstring folder(path, length);
	size_t const slash = folder.find_last_of(L"\\/");
	return(slash == std::wstring::npos ? std::wstring() : folder.substr(0, slash + 1));
}


bool Has_Voice(std::vector<VoiceType> const & voices, std::string const & name)
{
	for (VoiceType const & voice : voices) {
		if (_stricmp(voice.Name.c_str(), name.c_str()) == 0) return(true);
	}
	return(false);
}


bool Exists(std::wstring const & name)
{
	return(GetFileAttributesW(name.c_str()) != INVALID_FILE_ATTRIBUTES);
}


// The 64-bit helper needs the 64-bit Visual C++ runtime, beside it or in the 64-bit system
// folder (System32 for a 64-bit process, Sysnative for a 32-bit WOW64 process). Without it
// Windows would show a missing-DLL box.
bool Piper_Runtime_Present(std::wstring const & folder)
{
	std::wstring system;
	wchar_t dir[MAX_PATH] = {};
#ifdef _WIN64
	UINT const length = GetSystemDirectoryW(dir, MAX_PATH);
	if (length > 0 && length < MAX_PATH) {
		system = dir;
		if (system.back() != L'\\') system += L'\\';
	}
#else
	BOOL wow64 = FALSE;
	if (IsWow64Process(GetCurrentProcess(), &wow64) && wow64) {
		UINT const length = GetSystemWindowsDirectoryW(dir, MAX_PATH);
		if (length > 0 && length < MAX_PATH) {
			system = std::wstring(dir) + L"\\Sysnative\\";
		}
	} else {
		UINT const length = GetSystemDirectoryW(dir, MAX_PATH);
		if (length > 0 && length < MAX_PATH) {
			system = dir;
			if (system.back() != L'\\') system += L'\\';
		}
	}
#endif
	for (wchar_t const * name : {L"msvcp140.dll", L"vcruntime140.dll", L"vcruntime140_1.dll"}) {
		if (Exists(folder + name)) continue;
		if (system.empty() || !Exists(system + name)) return(false);
	}
	return(true);
}


std::string Read_Text(std::wstring const & name, DWORD limit)
{
	HANDLE const file = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE) return(std::string());
	std::string text(limit, '\0');
	DWORD got = 0;
	if (!ReadFile(file, text.data(), limit, &got, NULL)) got = 0;
	CloseHandle(file);
	text.resize(got);
	return(text);
}


// The string value of a key in a Piper model's .onnx.json; empty when the key is missing or not a string.
std::string Json_Text(std::string const & json, char const * key)
{
	std::string const quoted = std::string("\"") + key + "\"";
	size_t at = json.find(quoted);
	if (at == std::string::npos) return(std::string());
	at = json.find(':', at + quoted.size());
	if (at == std::string::npos) return(std::string());
	at = json.find_first_not_of(" \t\r\n", at + 1);
	if (at == std::string::npos || json[at] != '"') return(std::string());
	size_t const end = json.find('"', at + 1);
	return(end == std::string::npos ? std::string() : json.substr(at + 1, end - at - 1));
}


std::string Friendly_Name(std::string const & dataset)
{
	if (dataset == "ljspeech") return("LJ Speech");
	std::string out;
	bool start = true;
	for (char letter : dataset) {
		if (letter == '_' || letter == '-') {
			out += ' ';
			start = true;
			continue;
		}
		out += start ? (char)std::toupper((unsigned char)letter) : letter;
		start = false;
	}
	return(out);
}


// The language the player's CaptionLanguage names, as the two letters a voice reports ("en-US" is "en").
std::string Language_Code(char const * setting)
{
	std::string code;
	for (char const * at = setting; at != nullptr && *at != '\0' && *at != '-' && *at != '_'; at++) {
		code += (char)std::tolower((unsigned char)*at);
	}
	return(code.empty() ? std::string("en") : code);
}


// " (English, US)", or nothing when the voice does not say.
std::string Language_Label(VoiceType const & voice)
{
	if (voice.LanguageName.empty()) return(std::string());
	std::string const region = voice.Region == "GB" ? std::string("UK") : voice.Region;
	return(" (" + voice.LanguageName + (region.empty() ? std::string() : ", " + region) + ")");
}


void Describe_Language(LCID language, VoiceType & voice)
{
	wchar_t text[64] = {};
	if (GetLocaleInfoW(language, LOCALE_SISO639LANGNAME, text, 64) > 0) voice.Language = Narrow(text, CP_ACP);
	if (GetLocaleInfoW(language, LOCALE_SENGLISHLANGUAGENAME, text, 64) > 0) voice.LanguageName = Narrow(text, CP_ACP);
	if (GetLocaleInfoW(language, LOCALE_SISO3166CTRYNAME, text, 64) > 0) voice.Region = Narrow(text, CP_ACP);
}


// Piper voices are <game>\Piper\voices\<name>.onnx, each beside its .onnx.json.
void Find_Piper_Voices(std::vector<VoiceType> & voices)
{
	std::wstring const folder = Game_Folder() + L"Piper\\";
	if (!Exists(folder + L"piper.exe")) return;
	if (!Piper_Runtime_Present(folder)) {
		Log("Piper needs the 64-bit Visual C++ runtime; only Windows voices are offered");
		return;
	}
	PiperExe = folder + L"piper.exe";

	WIN32_FIND_DATAW find;
	HANDLE const search = FindFirstFileW((folder + L"voices\\*.onnx").c_str(), &find);
	if (search == INVALID_HANDLE_VALUE) return;
	do {
		std::wstring const file = find.cFileName;
		if (file.size() <= 5 || _wcsicmp(file.c_str() + file.size() - 5, L".onnx") != 0) continue;
		std::wstring const model = folder + L"voices\\" + file;
		if (!Exists(model + L".json")) continue;

		// "en_US-ljspeech-medium" is stored as "Piper ljspeech".
		std::wstring stem = file.substr(0, file.size() - 5);
		size_t const first = stem.find(L'-');
		size_t const last = stem.rfind(L'-');
		if (first != std::wstring::npos && last > first + 1) stem = stem.substr(first + 1, last - first - 1);
		std::string const name = "Piper " + Narrow(stem, CP_ACP);
		if (Has_Voice(voices, name)) continue;

		VoiceType voice;
		voice.Name = name;
		voice.Piper = true;
		voice.Model = model;
		std::string const json = Read_Text(model + L".json", 16384);
		std::string const code = Json_Text(json, "code");
		size_t const underscore = code.find('_');
		voice.Language = Language_Code(code.c_str());
		if (underscore != std::string::npos) voice.Region = code.substr(underscore + 1);
		voice.LanguageName = Json_Text(json, "name_english");
		std::string dataset = Json_Text(json, "dataset");
		if (dataset.empty()) dataset = Narrow(stem, CP_ACP);
		voice.Label = "Piper: " + Friendly_Name(dataset) + Language_Label(voice);
		voices.push_back(voice);
	} while (FindNextFileW(search, &find));
	FindClose(search);
}


void Find_Sapi_Voices(wchar_t const * category_id, bool onecore, std::vector<VoiceType> & voices)
{
	ISpObjectTokenCategory * category = nullptr;
	if (FAILED(CoCreateInstance(__uuidof(SpObjectTokenCategory), NULL, CLSCTX_ALL, __uuidof(ISpObjectTokenCategory), (void **)&category))) return;

	IEnumSpObjectTokens * list = nullptr;
	if (SUCCEEDED(category->SetId(category_id, FALSE)) && SUCCEEDED(category->EnumTokens(NULL, NULL, &list))) {
		ISpObjectToken * token = nullptr;
		while (list->Next(1, &token, NULL) == S_OK) {
			std::string name;
			wchar_t * description = nullptr;
			if (SUCCEEDED(token->GetStringValue(NULL, &description)) && description != nullptr) {
				name = Narrow(description, CP_ACP);
				CoTaskMemFree(description);
			}
			// "Microsoft Zira Desktop - English (United States)" is stored as "Microsoft Zira Desktop".
			size_t const dash = name.find(" - ");
			if (dash != std::string::npos) name.resize(dash);
			if (name.empty() || Has_Voice(voices, name)) {
				token->Release();
				continue;
			}
			VoiceType voice;
			voice.Name = name;
			voice.Token = token;
			voice.OneCore = onecore;
			voice.Natural = name.find("Natural") != std::string::npos;

			ISpDataKey * attributes = nullptr;
			if (SUCCEEDED(token->OpenKey(L"Attributes", &attributes))) {
				wchar_t * language = nullptr;
				if (SUCCEEDED(attributes->GetStringValue(L"Language", &language)) && language != nullptr) {
					Describe_Language((LCID)wcstoul(language, nullptr, 16), voice);
					CoTaskMemFree(language);
				}
				attributes->Release();
			}
			voice.Label = "Windows: " + name + Language_Label(voice);
			voices.push_back(voice);
		}
		list->Release();
	}
	category->Release();
}


// Higher is better: the game's language first, then a natural voice, then the newer voice set, then the player's own region.
int Voice_Score(VoiceType const & voice, std::string const & language)
{
	int score = 0;
	if (voice.Language == language) score += 1000;
	if (voice.Natural) score += 400;
	if (voice.OneCore) score += 200;
	if (!UserRegion.empty() && voice.Region == UserRegion) score += 30;
	if (voice.Region == "US") score += 20;
	return(score);
}


VoiceType const * Best_Voice(std::vector<VoiceType> const & voices, bool piper, std::string const & language)
{
	VoiceType const * best = nullptr;
	int best_score = 0;
	for (VoiceType const & voice : voices) {
		if (voice.Piper != piper || voice.Language != language) continue;
		int const score = Voice_Score(voice, language);
		if (best == nullptr || score > best_score) {
			best = &voice;
			best_score = score;
		}
	}
	return(best);
}


// The voice these settings speak with, or nullptr when none fits. A voice the player named wins;
// otherwise Piper if it is allowed and working, otherwise a Windows voice in the language. A voice
// in another language is only ever a voice the player named.
VoiceType const * Resolve(int engine, std::string const & name, std::string const & language, int failures, char const * & why)
{
	std::vector<VoiceType> const & voices = Shared().Voices;
	if (!name.empty()) {
		for (VoiceType const & voice : voices) {
			if (_stricmp(voice.Name.c_str(), name.c_str()) != 0) continue;
			if (!voice.Piper || failures < PIPER_FAILURES_MAX) {
				why = "chosen in Options";
				return(&voice);
			}
			break;
		}
	}
	bool const piper_allowed = engine != ACCESS_CHAT_ENGINE_WINDOWS;
	if (piper_allowed && failures < PIPER_FAILURES_MAX) {
		VoiceType const * voice = Best_Voice(voices, true, language);
		if (voice != nullptr) {
			why = engine == ACCESS_CHAT_ENGINE_PIPER ? "engine Piper" : "Automatic: Piper is present and working";
			return(voice);
		}
	}
	VoiceType const * voice = Best_Voice(voices, false, language);
	if (voice != nullptr) {
		if (engine == ACCESS_CHAT_ENGINE_WINDOWS) {
			why = "engine Windows";
		} else if (failures >= PIPER_FAILURES_MAX) {
			why = "Piper stopped working";
		} else {
			why = "no Piper voice in this language";
		}
	}
	return(voice);
}


void Sapi_Say(ISpObjectToken * token, JobType const & job, unsigned purges)
{
	if (!ComReady) return;
	if (Sapi == nullptr && FAILED(CoCreateInstance(__uuidof(SpVoice), NULL, CLSCTX_ALL, __uuidof(ISpVoice), (void **)&Sapi))) {
		Sapi = nullptr;
		Log("no Windows speech engine");
		return;
	}

	Sapi->SetVoice(token);
	Sapi->SetRate(std::clamp(job.Rate, -10, 10));
	Sapi->SetVolume((USHORT)std::clamp(job.Volume, 0, 100));
	// A chat line is never parsed as markup, so a player cannot steer the voice. Pitch is the one
	// exception: the only markup is ours, and the line inside it is escaped.
	std::wstring text = Widen(job.Text, CP_ACP);
	DWORD flags = SPF_ASYNC | SPF_PURGEBEFORESPEAK;
	int const pitch = std::clamp(job.Pitch, -10, 10);
	if (pitch != 0) {
		std::string escaped;
		for (char letter : job.Text) {
			switch (letter) {
				case '&':	escaped += "&amp;"; break;
				case '<':	escaped += "&lt;"; break;
				case '>':	escaped += "&gt;"; break;
				case '"':	escaped += "&quot;"; break;
				default:	escaped += letter; break;
			}
		}
		text = L"<pitch absmiddle=\"" + std::to_wstring(pitch) + L"\">" + Widen(escaped, CP_ACP) + L"</pitch>";
		flags |= SPF_IS_XML;
	} else {
		flags |= SPF_IS_NOT_XML;
	}
	if (FAILED(Sapi->Speak(text.c_str(), flags, NULL))) return;

	bool paused = false;
	while (Sapi->WaitUntilDone(40) == S_FALSE) {
		if (Interrupted(purges)) {
			Sapi->Speak(NULL, SPF_PURGEBEFORESPEAK, NULL);
			break;
		}
		bool const held = Held();
		if (held != paused) {
			if (held) Sapi->Pause();
			else Sapi->Resume();
			paused = held;
		}
	}
	if (paused) Sapi->Resume();
}


void Piper_Stop(void)
{
	if (Piper.Input != NULL) CloseHandle(Piper.Input);
	if (Piper.Process != NULL) {
		// End of input lets the helper finish by itself.
		if (WaitForSingleObject(Piper.Process, 300) != WAIT_OBJECT_0) TerminateProcess(Piper.Process, 1);
		CloseHandle(Piper.Process);
	}
	if (Piper.Output != NULL) CloseHandle(Piper.Output);
	if (Piper.Job != NULL) CloseHandle(Piper.Job);
	Piper = PiperType();
}


bool Piper_Start(std::wstring const & model, int rate)
{
	if (Piper.Process != NULL && Piper.Model == model && Piper.Rate == rate && WaitForSingleObject(Piper.Process, 0) == WAIT_TIMEOUT) {
		return(true);
	}
	Piper_Stop();

	SECURITY_ATTRIBUTES inheritable = {sizeof(inheritable), NULL, TRUE};
	HANDLE in_read = NULL;
	HANDLE in_write = NULL;
	HANDLE out_read = NULL;
	HANDLE out_write = NULL;
	if (!CreatePipe(&in_read, &in_write, &inheritable, 0)) return(false);
	if (!CreatePipe(&out_read, &out_write, &inheritable, 0)) {
		CloseHandle(in_read);
		CloseHandle(in_write);
		return(false);
	}
	SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0);
	SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);
	HANDLE const nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, NULL);

	// Only the three standard handles reach the helper, whatever else the game holds as inheritable.
	HANDLE inherit[3] = {in_read, out_write, nul};
	SIZE_T size = 0;
	InitializeProcThreadAttributeList(NULL, 1, 0, &size);
	std::vector<char> storage(size);
	LPPROC_THREAD_ATTRIBUTE_LIST attributes = (LPPROC_THREAD_ATTRIBUTE_LIST)storage.data();
	bool const listed = nul != INVALID_HANDLE_VALUE && size > 0 && InitializeProcThreadAttributeList(attributes, 1, 0, &size);
	bool ok = listed && UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), NULL, NULL);

	STARTUPINFOEXW startup = {};
	startup.StartupInfo.cb = sizeof(startup);
	startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startup.StartupInfo.hStdInput = in_read;
	startup.StartupInfo.hStdOutput = out_write;
	startup.StartupInfo.hStdError = nul;
	startup.lpAttributeList = attributes;

	// SAPI's rate scale runs from a third of the speed to three times it; length_scale is its inverse.
	int const milli = (int)std::lround(std::pow(3.0, -std::clamp(rate, -10, 10) / 10.0) * 1000.0);
	wchar_t length[32];
	swprintf(length, 32, L"%d.%03d", milli / 1000, milli % 1000);
	std::wstring command = L"\"" + PiperExe + L"\" --model \"" + model + L"\" --json-input --quiet --length_scale " + length;
	std::wstring const folder = PiperExe.substr(0, PiperExe.find_last_of(L'\\') + 1);

	PROCESS_INFORMATION process = {};
	ok = ok && CreateProcessW(PiperExe.c_str(), command.data(), NULL, NULL, TRUE,
		EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
		NULL, folder.c_str(), &startup.StartupInfo, &process);
	DWORD const error = ok ? 0 : GetLastError();
	if (listed) DeleteProcThreadAttributeList(attributes);
	CloseHandle(in_read);
	CloseHandle(out_write);
	if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
	if (!ok) {
		CloseHandle(in_write);
		CloseHandle(out_read);
		Log("could not start Piper (error " + std::to_string(error) + ")");
		return(false);
	}

	// The job ends the helper with the game, even when the game is killed.
	HANDLE const job = CreateJobObjectW(NULL, NULL);
	if (job != NULL) {
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {};
		limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
		AssignProcessToJobObject(job, process.hProcess);
	}
	ResumeThread(process.hThread);
	CloseHandle(process.hThread);

	Piper.Process = process.hProcess;
	Piper.Job = job;
	Piper.Input = in_write;
	Piper.Output = out_read;
	Piper.Model = model;
	Piper.Rate = rate;
	Piper.Used = GetTickCount();
	return(true);
}


// Waits for the helper's answer line; false when it exits or takes too long.
bool Piper_Answer(void)
{
	DWORD const start = GetTickCount();
	for (;;) {
		size_t const end = Piper.Pending.find('\n');
		if (end != std::string::npos) {
			Piper.Pending.erase(0, end + 1);
			return(true);
		}
		DWORD waiting = 0;
		if (!PeekNamedPipe(Piper.Output, NULL, 0, NULL, &waiting, NULL)) return(false);
		if (waiting > 0) {
			char buffer[512];
			DWORD got = 0;
			if (!ReadFile(Piper.Output, buffer, std::min<DWORD>(waiting, sizeof(buffer)), &got, NULL)) return(false);
			Piper.Pending.append(buffer, got);
			continue;
		}
		if (Shared().Stopping || GetTickCount() - start > PIPER_ANSWER_MS) return(false);
		if (WaitForSingleObject(Piper.Process, 20) != WAIT_TIMEOUT) return(false);
	}
}


std::wstring Temp_Wave_Name(void)
{
	wchar_t folder[MAX_PATH] = {};
	DWORD const length = GetTempPathW(MAX_PATH, folder);
	if (length == 0 || length >= MAX_PATH) return(std::wstring());
	// The helper takes the path as UTF-8 and may not open a name outside the ANSI code page, so the short name is used.
	wchar_t brief[MAX_PATH] = {};
	DWORD const short_length = GetShortPathNameW(folder, brief, MAX_PATH);
	wchar_t name[64];
	swprintf(name, 64, L"OpenTS-chatspeech-%lu.wav", GetCurrentProcessId());
	return(std::wstring(short_length > 0 && short_length < MAX_PATH ? brief : folder) + name);
}


bool Wave_Load(std::wstring const & name, WAVEFORMATEX & format, std::vector<char> & samples)
{
	HANDLE const file = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE) return(false);
	LARGE_INTEGER size = {};
	std::vector<char> data;
	bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= 44 && size.QuadPart <= 64 * 1024 * 1024;
	if (ok) {
		data.resize((size_t)size.QuadPart);
		DWORD got = 0;
		ok = ReadFile(file, data.data(), (DWORD)data.size(), &got, NULL) && got == data.size();
	}
	CloseHandle(file);
	if (!ok || std::memcmp(data.data(), "RIFF", 4) != 0 || std::memcmp(data.data() + 8, "WAVE", 4) != 0) return(false);

	bool have_format = false;
	size_t at = 12;
	while (at + 8 <= data.size()) {
		DWORD length = 0;
		std::memcpy(&length, data.data() + at + 4, 4);
		size_t const body = at + 8;
		length = (DWORD)std::min<size_t>(length, data.size() - body);
		if (std::memcmp(data.data() + at, "fmt ", 4) == 0 && length >= 16) {
			std::memset(&format, 0, sizeof(format));
			std::memcpy(&format, data.data() + body, 16);
			have_format = true;
		} else if (std::memcmp(data.data() + at, "data", 4) == 0) {
			samples.assign(data.begin() + body, data.begin() + body + length);
			break;
		}
		at = body + length + (length & 1);
	}
	return(have_format && format.wFormatTag == WAVE_FORMAT_PCM && format.wBitsPerSample == 16 && samples.size() >= 2);
}


void Wave_Play(WAVEFORMATEX const & format, std::vector<char> & samples, unsigned purges)
{
	HANDLE const done = CreateEventW(NULL, FALSE, FALSE, NULL);
	if (done == NULL) return;
	HWAVEOUT out = NULL;
	if (waveOutOpen(&out, WAVE_MAPPER, &format, (DWORD_PTR)done, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
		CloseHandle(done);
		return;
	}

	WAVEHDR header = {};
	header.lpData = samples.data();
	header.dwBufferLength = (DWORD)samples.size();
	if (waveOutPrepareHeader(out, &header, sizeof(header)) == MMSYSERR_NOERROR) {
		if (waveOutWrite(out, &header, sizeof(header)) == MMSYSERR_NOERROR) {
			bool paused = false;
			while ((*(DWORD volatile *)&header.dwFlags & WHDR_DONE) == 0) {
				WaitForSingleObject(done, 40);
				if (Interrupted(purges)) break;
				bool const held = Held();
				if (held != paused) {
					if (held) waveOutPause(out);
					else waveOutRestart(out);
					paused = held;
				}
			}
			waveOutReset(out);
		}
		waveOutUnprepareHeader(out, &header, sizeof(header));
	}
	waveOutClose(out);
	CloseHandle(done);
}


// Speaks one line with a Piper voice; false when Piper could not, so a Windows voice says it.
bool Piper_Say(VoiceType const & voice, JobType const & job, unsigned purges)
{
	std::wstring const wave = Temp_Wave_Name();
	if (wave.empty() || !Piper_Start(voice.Model, job.Rate)) {
		PiperFailures++;
		return(false);
	}

	std::string const request = "{\"text\": \"" + Json_Escape(Narrow(Widen(job.Text, CP_ACP), CP_UTF8))
		+ "\", \"output_file\": \"" + Json_Escape(Narrow(wave, CP_UTF8)) + "\"}\n";
	DWORD wrote = 0;
	bool ok = WriteFile(Piper.Input, request.data(), (DWORD)request.size(), &wrote, NULL) && wrote == request.size();
	ok = ok && Piper_Answer();
	if (!ok) {
		if (Shared().Stopping) return(true);
		Log("Piper did not answer; a Windows voice reads the line");
		Piper_Stop();
		DeleteFileW(wave.c_str());
		PiperFailures++;
		return(false);
	}
	PiperFailures = 0;
	Piper.Used = GetTickCount();

	WAVEFORMATEX format = {};
	std::vector<char> samples;
	bool const loaded = Wave_Load(wave, format, samples);
	DeleteFileW(wave.c_str());
	if (Interrupted(purges)) return(true);
	if (!loaded) return(false);

	short * sample = (short *)samples.data();
	int const volume = std::clamp(job.Volume, 0, 100);
	for (size_t index = 0; index < samples.size() / 2; index++) {
		sample[index] = (short)(sample[index] * volume / 100);
	}
	Wave_Play(format, samples, purges);
	return(true);
}


// Writes one line to the log each time the engine or voice in use changes.
void Announce(VoiceType const * voice, char const * why, std::string const & language)
{
	std::string line = voice != nullptr ? "speaking with " + voice->Label + " (" + why + ")"
		: "no voice for language \"" + language + "\"; nothing is spoken until another engine, language or voice is chosen";
	if (line == LastAnnounced) return;
	LastAnnounced = line;
	Log(line);
}


void Say(JobType const & job)
{
	unsigned const purges = Shared().Purges;
	char const * why = "";
	VoiceType const * voice = Resolve(job.Engine, job.Voice, job.Language, PiperFailures, why);
	Announce(voice, why, job.Language);
	if (voice != nullptr && voice->Piper) {
		if (Piper_Say(*voice, job, purges)) return;
		if (PiperFailures == PIPER_FAILURES_MAX) {
			Log("Piper failed " + std::to_string(PIPER_FAILURES_MAX) + " times in a row; Windows voices are used until the game restarts or TEST is pressed");
		}
		voice = Resolve(ACCESS_CHAT_ENGINE_WINDOWS, std::string(), job.Language, PiperFailures, why);
		why = "Piper did not work";
		Announce(voice, why, job.Language);
	}
	if (voice != nullptr && !Interrupted(purges)) {
		Sapi_Say(voice->Token, job, purges);
	}
}


DWORD WINAPI Worker(LPVOID)
{
	SharedType & shared = Shared();
	HRESULT const com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	ComReady = SUCCEEDED(com);

	std::vector<VoiceType> voices;
	Find_Piper_Voices(voices);
	if (ComReady) {
		Find_Sapi_Voices(SAPI_VOICES, false, voices);
		Find_Sapi_Voices(ONECORE_VOICES, true, voices);
	}
	size_t const piper_count = std::count_if(voices.begin(), voices.end(), [](VoiceType const & voice) { return(voice.Piper); });
	std::stable_sort(voices.begin() + piper_count, voices.end(), [](VoiceType const & a, VoiceType const & b) {
		if (a.LanguageName != b.LanguageName) return(a.LanguageName < b.LanguageName);
		if (a.Region != b.Region) return(a.Region < b.Region);
		if (a.OneCore != b.OneCore) return(a.OneCore);
		return(a.Name < b.Name);
	});
	wchar_t region[16] = {};
	if (GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SISO3166CTRYNAME, region, 16) > 0) UserRegion = Narrow(region, CP_ACP);
	{
		std::lock_guard<std::mutex> lock(shared.Lock);
		shared.Voices = voices;
		shared.Log.push_back(std::to_string(voices.size()) + " voices: " + std::to_string(piper_count) + " Piper, "
			+ std::to_string(voices.size() - piper_count) + " Windows" + (PiperExe.empty() ? "; Piper is not installed" : ""));
	}
	shared.Ready = true;

	while (!shared.Stopping) {
		JobType job;
		bool have = false;
		{
			std::unique_lock<std::mutex> lock(shared.Lock);
			shared.Wake.wait_for(lock, std::chrono::milliseconds(100));
			if (!shared.Stopping && !shared.Queue.empty() && !Held()) {
				job = std::move(shared.Queue.front());
				shared.Queue.pop_front();
				have = true;
			}
		}
		if (have) {
			Say(job);
		} else if (Piper.Process != NULL && GetTickCount() - Piper.Used > PIPER_IDLE_MS) {
			Piper_Stop();
		}
	}

	Piper_Stop();
	if (Sapi != nullptr) {
		Sapi->Release();
		Sapi = nullptr;
	}
	if (ComReady) CoUninitialize();
	return(0);
}


void Start(void)
{
	if (Started) return;
	Started = true;
	Shared().Heartbeat = GetTickCount();
	Thread = CreateThread(NULL, 0, Worker, NULL, 0, NULL);
	if (Thread == NULL) {
		DebugString("Chat speech: no worker thread (error %lu)\n", GetLastError());
		Shared().Ready = true;
	}
}


void Queue_Line(std::string const & text, bool purge)
{
	// A background test run opens no audio device of any kind.
	if (Spawner_Background()) return;
	if (text.empty()) return;
	Start();
	if (Thread == NULL) return;

	JobType job;
	job.Text = text;
	job.Voice = AccessOptions.ChatVoice;
	job.Engine = AccessOptions.ChatEngine;
	job.Language = Language_Code(AccessOptions.CaptionLanguage);
	job.Pitch = AccessOptions.ChatSpeechPitch;
	job.Rate = AccessOptions.ChatSpeechRate;
	job.Volume = AccessOptions.ChatSpeechVolume;

	SharedType & shared = Shared();
	{
		std::lock_guard<std::mutex> lock(shared.Lock);
		if (purge) {
			shared.Queue.clear();
			shared.Purges++;
		}
		while (shared.Queue.size() >= QUEUE_MAX) shared.Queue.pop_front();
		shared.Queue.push_back(job);
	}
	shared.Wake.notify_one();
}

}


void Chat_Speech_Incoming(HouseClass const * sender, ChatScopeType scope, char const * text)
{
	if (!AccessOptions.ChatSpeech || sender == nullptr || text == nullptr) return;
	if (AccessOptions.ChatSpeechFrom == ACCESS_CHAT_FROM_PRIVATE && scope != ChatScopeType::Player) return;
	if (AccessOptions.ChatSpeechFrom == ACCESS_CHAT_FROM_ALLIES && scope == ChatScopeType::Everyone) return;

	std::string line = Clean_Text(text);
	if (line.empty()) return;
	if (AccessOptions.ChatSpeechNames) {
		char const * how = "says";
		switch (scope) {
			case ChatScopeType::Allies:		how = "says to allies"; break;
			case ChatScopeType::Player:		how = "says privately"; break;
			case ChatScopeType::Observers:	how = "says to observers"; break;
			default:						break;
		}
		line = Clean_Text((char const *)sender->IniName) + " " + how + ": " + line;
	}
	Queue_Line(line, false);
}


void Chat_Speech_Own(char const * text)
{
	if (!AccessOptions.ChatSpeech || !AccessOptions.ChatSpeechOwn || text == nullptr) return;
	std::string line = Clean_Text(text);
	if (line.empty()) return;
	if (AccessOptions.ChatSpeechNames) line = "You say: " + line;
	Queue_Line(line, false);
}


void Chat_Speech_Test(void)
{
	// A Piper that gave up gets another try, so TEST shows whether it works now.
	PiperFailures = 0;
	Queue_Line(AccessOptions.ChatSpeechNames ? "Commander says: this is how chat lines will sound." : "This is how chat lines will sound.", true);
}


void Chat_Speech_Stop(void)
{
	if (Thread == NULL) return;
	SharedType & shared = Shared();
	{
		std::lock_guard<std::mutex> lock(shared.Lock);
		shared.Queue.clear();
		shared.Purges++;
	}
	shared.Wake.notify_one();
}


void Chat_Speech_Service(void)
{
	if (Thread == NULL) return;
	SharedType & shared = Shared();
	bool hold = !GameInFocus || Movie_Is_Playing();
	if (!hold) hold = Is_Speaking();
	shared.Hold = hold;
	shared.Heartbeat = GetTickCount();

	std::vector<std::string> log;
	{
		std::lock_guard<std::mutex> lock(shared.Lock);
		log.swap(shared.Log);
	}
	for (std::string const & line : log) {
		DebugString("Chat speech: %s\n", line.c_str());
	}
}


void Chat_Speech_Shutdown(void)
{
	if (Thread == NULL) return;
	SharedType & shared = Shared();
	shared.Stopping = true;
	shared.Wake.notify_all();
	WaitForSingleObject(Thread, 1000);
	CloseHandle(Thread);
	Thread = NULL;
}


int Chat_Speech_Voice_Count(void)
{
	Start();
	return(Shared().Ready ? (int)Shared().Voices.size() : -1);
}


char const * Chat_Speech_Voice_Name(int index)
{
	SharedType & shared = Shared();
	if (!shared.Ready || index < 0 || index >= (int)shared.Voices.size()) return("");
	return(shared.Voices[index].Name.c_str());
}


int Chat_Speech_Voice_Index(char const * name)
{
	SharedType & shared = Shared();
	if (!shared.Ready || name == nullptr || *name == '\0') return(-1);
	for (int index = 0; index < (int)shared.Voices.size(); index++) {
		if (_stricmp(shared.Voices[index].Name.c_str(), name) == 0) return(index);
	}
	return(-1);
}


char const * Chat_Speech_Voice_Label(int index)
{
	SharedType & shared = Shared();
	if (!shared.Ready || index < 0 || index >= (int)shared.Voices.size()) return("");
	return(shared.Voices[index].Label.c_str());
}


bool Chat_Speech_Voice_Listed(int index)
{
	SharedType & shared = Shared();
	if (!shared.Ready || index < 0 || index >= (int)shared.Voices.size()) return(false);
	VoiceType const & voice = shared.Voices[index];
	if (AccessOptions.ChatEngine == ACCESS_CHAT_ENGINE_PIPER && !voice.Piper) return(false);
	if (AccessOptions.ChatEngine == ACCESS_CHAT_ENGINE_WINDOWS && voice.Piper) return(false);
	return(AccessOptions.ChatVoiceAllLanguages || voice.Language == Language_Code(AccessOptions.CaptionLanguage));
}


bool Chat_Speech_Piper_Present(void)
{
	SharedType & shared = Shared();
	if (!shared.Ready) return(false);
	for (VoiceType const & voice : shared.Voices) {
		if (voice.Piper) return(true);
	}
	return(false);
}


char const * Chat_Speech_Resolved(bool * can_pitch)
{
	SharedType & shared = Shared();
	if (can_pitch != nullptr) *can_pitch = false;
	if (!shared.Ready) return("");
	char const * why = "";
	VoiceType const * voice = Resolve(AccessOptions.ChatEngine, AccessOptions.ChatVoice, Language_Code(AccessOptions.CaptionLanguage), PiperFailures, why);
	if (voice == nullptr) return("");
	if (can_pitch != nullptr) *can_pitch = !voice->Piper;
	return(voice->Label.c_str());
}


char const * Chat_Speech_Language_Name(void)
{
	static std::string name;
	std::string const code = Language_Code(AccessOptions.CaptionLanguage);
	wchar_t text[80] = {};
	std::wstring const wide = Widen(code, CP_ACP);
	name = GetLocaleInfoEx(wide.c_str(), LOCALE_SENGLISHLANGUAGENAME, text, 80) > 0 ? Narrow(text, CP_ACP) : code;
	return(name.c_str());
}
