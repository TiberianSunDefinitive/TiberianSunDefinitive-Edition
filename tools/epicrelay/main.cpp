// Developer executable. Only the launcher sees the protocol on the inherited pipes.

#ifdef OPENTS_PROFILE_HELPER
#include "cloud.h"
#include "friends.h"
#else
#include "lobby.h"
#include "relay.h"
#endif

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#ifdef OPENTS_PROFILE_HELPER
#include <shlobj.h>
#include <bcrypt.h>
#else
#include <mmsystem.h>
#endif

#include <algorithm>
#include <array>
#include <utility>

namespace {

// A remembered sign-in is replaced each time it is used, so two helpers must not use it at once.
class SignInTurnClass
{
	public:
		~SignInTurnClass(void) {End();}
		void Take(void)
		{
			Mutex = CreateMutexW(nullptr, FALSE, L"Local\\OpenTSEpicSignIn");
			if (Mutex) Held = WaitForSingleObject(Mutex, 15'000) != WAIT_TIMEOUT;
		}
		void End(void)
		{
			if (Held) ReleaseMutex(Mutex);
			if (Mutex) CloseHandle(Mutex);
			Mutex = nullptr;
			Held = false;
		}

	private:
		HANDLE Mutex = nullptr;
		bool Held = false;
};

SignInTurnClass Turn;


bool Write_Line(std::string_view line)
{
	if (line.starts_with("READY")) Turn.End();
	std::string wire(line);
	wire.push_back('\n');
	DWORD written = 0;
	return(WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), wire.data(), static_cast<DWORD>(wire.size()), &written, nullptr)
		&& written == wire.size());
}


int Error(std::string_view line)
{
	Write_Line(line);
	return(1);
}


struct SettingsType
{
	std::array<std::array<char, 512>, 5> Fields{};
	bool Ask = false;
#ifdef OPENTS_PROFILE_HELPER
	std::array<char, 65> Key{};			// In use now.
	std::array<char, 65> ProductKey{};	// The same on every PC, for the file that carries the storage key.
	std::string Cache;
	bool OwnKey = false;				// The environment supplied Key.
	bool Friends = false;
#else
	bool Lobby = false;
#endif
};


#ifdef OPENTS_PROFILE_HELPER
constexpr char KEY_FILE[] = "OpenTSKeyV1.dat";
constexpr std::string_view HEX = "0123456789abcdef";


bool Is_Key(std::string_view text)
{
	return(text.size() == 64 && text.find_first_not_of("0123456789abcdefABCDEF") == text.npos);
}


std::string To_Hex(std::string_view bytes)
{
	std::string text;
	for (unsigned char const byte : bytes) {
		text.push_back(HEX[byte >> 4]);
		text.push_back(HEX[byte & 15]);
	}
	return(text);
}


// Not a secret: Epic's sign-in is what keeps other players out of these files.
bool Make_Product_Key(EOS_Platform_Options const & options, std::array<char, 65> & key)
{
	std::string text = "OpenTS cloud 1";
	for (char const * part : {options.ProductId, options.SandboxId, options.DeploymentId}) {
		text += '\n';
		text += part;
	}
	std::array<UCHAR, 32> digest{};
	if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(text.data()), static_cast<ULONG>(text.size()),
		digest.data(), static_cast<ULONG>(digest.size())) < 0) return(false);
	To_Hex({reinterpret_cast<char const *>(digest.data()), digest.size()}).copy(key.data(), 64);
	return(true);
}


bool Storage_Configured(EOS_Platform_Options & options, SettingsType & settings)
{
	auto & key = settings.Key;
	if (!Make_Product_Key(options, settings.ProductKey)) return(false);
	DWORD const length = GetEnvironmentVariableA("OPENTS_EOS_ENCRYPTION_KEY", key.data(), static_cast<DWORD>(key.size()));
	settings.OwnKey = length != 0;
	if (settings.OwnKey && (length != 64 || !Is_Key(key.data()))) return(false);
	if (!settings.OwnKey) key = settings.ProductKey;
	std::string_view const deployment(options.DeploymentId);
	if (deployment.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-") != std::string_view::npos) return(false);

	PWSTR folder = nullptr;
	if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder))) {
		CoTaskMemFree(folder);
		return(false);
	}
	auto & path = settings.Cache;
	int const size = WideCharToMultiByte(CP_UTF8, 0, folder, -1, nullptr, 0, nullptr, nullptr);
	path.resize(size);
	bool const valid = size > 1 && WideCharToMultiByte(CP_UTF8, 0, folder, -1, path.data(), size, nullptr, nullptr) == size;
	CoTaskMemFree(folder);
	if (!valid) return(false);
	path.pop_back();
	path += "\\OpenTS\\EpicProfile\\";
	path += deployment;
	options.EncryptionKey = key.data();
	options.CacheDirectory = path.c_str();
	return(true);
}
#endif


bool Configured(EOS_Platform_Options & options, SettingsType & settings)
{
	constexpr std::array names{"OPENTS_EOS_PRODUCT_ID", "OPENTS_EOS_SANDBOX_ID", "OPENTS_EOS_DEPLOYMENT_ID",
		"OPENTS_EOS_CLIENT_ID", "OPENTS_EOS_CLIENT_SECRET"};
	auto & fields = settings.Fields;
	for (std::size_t i = 0; i < fields.size(); ++i) {
		auto & buffer = fields[i];
		DWORD const size = GetEnvironmentVariableA(names[i], buffer.data(), static_cast<DWORD>(buffer.size()));
		if (size == 0 || size >= buffer.size()) return(false);
	}
	options.ApiVersion = EOS_PLATFORM_OPTIONS_API_LATEST;
	options.Flags = EOS_PF_DISABLE_OVERLAY | EOS_PF_DISABLE_SOCIAL_OVERLAY;
	options.ProductId = fields[0].data();
	options.SandboxId = fields[1].data();
	options.DeploymentId = fields[2].data();
	options.ClientCredentials.ClientId = fields[3].data();
	options.ClientCredentials.ClientSecret = fields[4].data();
#ifdef OPENTS_PROFILE_HELPER
	return(settings.Friends || Storage_Configured(options, settings));
#else
	return(true);
#endif
}


bool Online(EOS_HPlatform platform)
{
	return(EOS_Platform_GetConnectInterface(platform)
		&& EOS_Platform_SetApplicationStatus(platform, EOS_EApplicationStatus::EOS_AS_Foreground) == EOS_EResult::EOS_Success
		&& EOS_Platform_SetNetworkStatus(platform, EOS_ENetworkStatus::EOS_NS_Online) == EOS_EResult::EOS_Success);
}


#ifdef OPENTS_PROFILE_HELPER
std::string Caught;


bool Catch_Line(std::string_view line)
{
	if (line == "SIGNIN") return(Write_Line(line));
	Caught = line;
	return(true);
}


// Runs the service until it answers. Empty once the game has gone.
std::string Answer(EOS_HPlatform platform, CloudClass & service)
{
	HANDLE const input = GetStdHandle(STD_INPUT_HANDLE);
	while (Caught.empty() && service.Running() && PeekNamedPipe(input, nullptr, 0, nullptr, nullptr, nullptr)) {
		EOS_Platform_Tick(platform);
		service.Tick(GetTickCount64());
		Sleep(4);
	}
	return(std::exchange(Caught, std::string()));
}


enum class KeyStep {FIND, PROVE, STORE};


// Files are encrypted with a key Epic does not hold. A copy of it kept with the account opens them on another PC.
// The key is stored only after it has opened the player's record, as a wrong one would shut the account out.
std::string Settle_Key(EOS_HPlatform platform, SettingsType & settings, KeyStep step, bool & missing)
{
	auto const storage = EOS_Platform_GetPlayerDataStorageInterface(platform);
	auto const auth = EOS_Platform_GetAuthInterface(platform);
	if (!Online(platform) || !storage || !auth) return("ERROR SDK");
	CloudClass service(EOS_Platform_GetConnectInterface(platform), storage, nullptr, nullptr, Catch_Line, auth,
		!settings.Ask ? AskType::NEVER : step == KeyStep::FIND ? AskType::ALWAYS : AskType::IF_NEEDED,
		step == KeyStep::PROVE ? nullptr : KEY_FILE);
	auto const ask = [&](std::string const & command) {
		service.Feed(command + "\n");
		return(Answer(platform, service));
	};
	service.Start(GetTickCount64());
	std::string line = Answer(platform, service);
	if (!line.starts_with("READY ")) return(line.empty() ? "ERROR LOST" : line);

	line = ask("READ");
	std::string const stored = "PROFILE " + To_Hex({settings.Key.data(), 64});
	if (step == KeyStep::PROVE && (line == "EMPTY" || line.starts_with("PROFILE "))) return(std::string());
	if (line == "EMPTY") {
		missing = true;
		if (step != KeyStep::STORE) return(std::string());
		line = ask("WRITE " + stored.substr(8));
		return(line == "SAVED" ? std::string() : line.empty() ? "ERROR LOST" : line);
	}
	if (!line.starts_with("PROFILE ")) return(line.empty() ? "ERROR LOST" : line);
	if (line.size() != stored.size()) return("ERROR KEY");
	std::string found;
	for (std::size_t i = 8; i < line.size(); i += 2) {
		auto const high = HEX.find(line[i]);
		auto const low = HEX.find(line[i + 1]);
		if (high == HEX.npos || low == HEX.npos) return("ERROR KEY");
		found.push_back(static_cast<char>(high * 16 + low));
	}
	// Replacing either key would leave the files made with it unreadable.
	if (!Is_Key(found) || (settings.OwnKey && _stricmp(found.c_str(), settings.Key.data()) != 0)) return("ERROR KEY");
	if (!settings.OwnKey) found.copy(settings.Key.data(), 64);
	return(std::string());
}
#endif


#ifdef OPENTS_PROFILE_HELPER
constexpr DWORD PAUSE = 4;


bool Outlives_Pipes(auto const &)
{
	return(false);
}
#else
constexpr DWORD PAUSE = 1;	// Each datagram waits for this in both helpers.
constexpr DWORD LEAVE_TIME = 2000;


bool Outlives_Pipes(RelayClass const & relay)
{
	return(relay.Handed_Over());
}
#endif


int Serve(EOS_HPlatform platform, auto & service)
{
	HANDLE const input = GetStdHandle(STD_INPUT_HANDLE);
	service.Start(GetTickCount64());
	while (service.Running()) {
		DWORD waiting = 0;
		if (!PeekNamedPipe(input, nullptr, 0, nullptr, &waiting, nullptr) && !Outlives_Pipes(service)) break;
		if (waiting > 0) {
			std::array<char, 8192> buffer;
			DWORD count = 0;
			if (!ReadFile(input, buffer.data(), std::min(waiting, static_cast<DWORD>(buffer.size())), &count, nullptr) || !count) break;
			service.Feed({buffer.data(), count});
			if (!service.Running()) break;
		}
		EOS_Platform_Tick(platform);
		service.Tick(GetTickCount64());
		if (!waiting) Sleep(PAUSE);
	}
	return(service.Failed() ? 1 : 0);
}


#ifndef OPENTS_PROFILE_HELPER
int Serve_Lobby(EOS_HPlatform platform, bool ask)
{
	auto const connect = EOS_Platform_GetConnectInterface(platform);
	auto const auth = EOS_Platform_GetAuthInterface(platform);
	LobbyClass::ServicesType const services{connect, EOS_Platform_GetLobbyInterface(platform),
		EOS_Platform_GetFriendsInterface(platform), EOS_Platform_GetUserInfoInterface(platform),
		EOS_Platform_GetPresenceInterface(platform)};
	if (!auth || !services.Lobby || !services.Friends || !services.Users || !services.Presence) return(Error("ERROR SDK"));
	LobbyClass lobby(services, Write_Line);
	RelayClass relay(connect, EOS_Platform_GetP2PInterface(platform), Write_Line, &lobby, auth, ask ? AskType::ALWAYS : AskType::NEVER);
	int const result = Serve(platform, relay);

	// Epic would otherwise list the game for a while after its player has gone.
	lobby.End(0);
	std::uint64_t const end = GetTickCount64() + LEAVE_TIME;
	while (!lobby.Is_Out() && GetTickCount64() < end) {
		EOS_Platform_Tick(platform);
		lobby.Tick(GetTickCount64());
		Sleep(PAUSE);
	}
	return(result);
}
#endif


int Run(EOS_HPlatform platform, SettingsType const & settings)
{
	EOS_HConnect const connect = EOS_Platform_GetConnectInterface(platform);
	if (!Online(platform)) return(Error("ERROR SDK"));

#ifdef OPENTS_PROFILE_HELPER
	auto const storage = EOS_Platform_GetPlayerDataStorageInterface(platform);
	auto const achievements = EOS_Platform_GetAchievementsInterface(platform);
	auto const stats = EOS_Platform_GetStatsInterface(platform);
	auto const auth = EOS_Platform_GetAuthInterface(platform);
	if (settings.Friends) {
		FriendsClass::ServicesType const services{EOS_Platform_GetFriendsInterface(platform),
			EOS_Platform_GetUserInfoInterface(platform), EOS_Platform_GetCustomInvitesInterface(platform),
			EOS_Platform_GetPresenceInterface(platform)};
		if (!auth || !services.Friends || !services.Users || !services.Invites || !services.Presence) return(Error("ERROR SDK"));
		FriendsClass service(connect, auth, services, Write_Line, settings.Ask ? AskType::ALWAYS : AskType::NEVER);
		return(Serve(platform, service));
	}
	if (!storage || !achievements || !stats || !auth) return(Error("ERROR SDK"));
	CloudClass service(connect, storage, achievements, stats, Write_Line, auth, settings.Ask ? AskType::IF_NEEDED : AskType::NEVER);
#else
	auto const p2p = EOS_Platform_GetP2PInterface(platform);
	if (!p2p) return(Error("ERROR SDK"));
	// Windows wakes a waiting program only every 16 ms unless it is asked for more.
	timeBeginPeriod(1);
	if (settings.Lobby) return(Serve_Lobby(platform, settings.Ask));
	RelayClass service(connect, p2p, Write_Line);
#endif
	return(Serve(platform, service));
}

}


int main(int argc, char ** argv)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX | SEM_NOGPFAULTERRORBOX);
	EOS_Platform_Options options{};
	SettingsType settings{};
	std::string_view const mode = argc > 1 ? argv[1] : "";
	settings.Ask = mode.ends_with("sign-in");
#ifdef OPENTS_PROFILE_HELPER
	settings.Friends = mode.starts_with("--friends");
#else
	settings.Lobby = mode.starts_with("--lobby");
#endif
	if (!Configured(options, settings)) return(Error("ERROR CONFIG"));
	if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE
		|| GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE) return(Error("ERROR PROTOCOL"));

	// Resolve the delayed SDK import from the helper directory or the configured SDK, never the working directory.
	if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)) return(Error("ERROR SDK"));
	std::wstring directory = EOS_SDK_BIN;
	std::replace(directory.begin(), directory.end(), L'/', L'\\');
	AddDllDirectory(directory.c_str());
	if (!LoadLibraryExW(L"EOSSDK-Win64-Shipping.dll", nullptr, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)) return(Error("ERROR SDK"));

	EOS_InitializeOptions init{};
	init.ApiVersion = EOS_INITIALIZE_API_LATEST;
	init.ProductName = "OpenTS";
	init.ProductVersion = "1.0";
	if (EOS_Initialize(&init) != EOS_EResult::EOS_Success) return(Error("ERROR SDK"));

#ifdef OPENTS_PROFILE_HELPER
	Turn.Take();
	// The key is fixed when a platform is created, so finding it takes a platform of its own.
	if (!settings.Friends && (settings.Ask || !settings.OwnKey)) {
		std::string const cache = settings.Cache + "-key";
		bool missing = false;
		auto const settle = [&](KeyStep step) {
			options.EncryptionKey = step == KeyStep::PROVE ? settings.Key.data() : settings.ProductKey.data();
			options.CacheDirectory = step == KeyStep::PROVE ? settings.Cache.c_str() : cache.c_str();
			EOS_HPlatform const own = EOS_Platform_Create(&options);
			std::string const error = own ? Settle_Key(own, settings, step, missing) : "ERROR SDK";
			if (own) EOS_Platform_Release(own);
			return(error);
		};
		std::string error = settle(KeyStep::FIND);
		if (error.empty() && missing && settings.Ask) {
			error = settle(KeyStep::PROVE);
			if (error.empty()) error = settle(KeyStep::STORE);
		}
		if (!error.empty()) {
			EOS_Shutdown();
			return(Error(error));
		}
		options.EncryptionKey = settings.Key.data();
		options.CacheDirectory = settings.Cache.c_str();
	}
#else
	if (settings.Lobby) Turn.Take();
#endif
	EOS_HPlatform const platform = EOS_Platform_Create(&options);
	int const result = platform ? Run(platform, settings) : Error("ERROR SDK");
	if (platform) EOS_Platform_Release(platform);
	EOS_Shutdown();
	return(result);
}
