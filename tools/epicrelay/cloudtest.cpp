// Drive production callbacks offline. No SDK library, deployment or player data required.
#include "cloud.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace {

using Result = EOS_EResult;
using ReadResult = EOS_PlayerDataStorage_EReadResult;
using WriteResult = EOS_PlayerDataStorage_EWriteResult;
using Request = EOS_HPlayerDataStorageFileTransferRequest;
constexpr char FILE_NAME[] = "OpenTSCommanderV1.dat";
constexpr char LOCAL_ID[] = "0123456789abcdef0123456789abcdef";
auto const LOCAL = reinterpret_cast<EOS_ProductUserId>(1);
auto const OTHER = reinterpret_cast<EOS_ProductUserId>(2);
auto const TOKEN = reinterpret_cast<EOS_ContinuanceToken>(4);
auto const AUTH = reinterpret_cast<EOS_HAuth>(5);
auto const EPIC = reinterpret_cast<EOS_EpicAccountId>(6);
auto const HANDLE = reinterpret_cast<Request>(3);
int Failures = 0;


struct DoubleType
{
	std::vector<std::string> Output;
	std::string ExpectedFile = FILE_NAME;
	bool LoggedOut = false;
	bool Waiting = false;
	bool WrongUser = false;
	Result Query = Result::EOS_Success;
	Result Upload = Result::EOS_Success;
	std::uint32_t Size = 3;
	int Queries = 0;
	int Transfers = 0;
	int Cancelled = 0;
	int Released = 0;
	int Awards = 0;
	int Ingests = 0;
	void * Session = nullptr;
	EOS_PlayerDataStorage_OnReadFileDataCallback Reader = nullptr;
	EOS_PlayerDataStorage_OnReadFileCompleteCallback EndRead = nullptr;
	EOS_PlayerDataStorage_OnWriteFileDataCallback Writer = nullptr;
	EOS_PlayerDataStorage_OnWriteFileCompleteCallback EndWrite = nullptr;
	Result Delete = Result::EOS_Success;
	int Deletes = 0;
	std::vector<EOS_ELoginCredentialType> Logins;
	Result Remembered = Result::EOS_NotFound;	// Signing in without the browser.
	Result Portal = Result::EOS_Success;
	Result Link = Result::EOS_Success;
	bool KnownAccount = false;
	int DeviceLogins = 0;
	int Links = 0;
	int Forgets = 0;
};

DoubleType Mock;


void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("Failed %s\n", what);
		++Failures;
	}
}


bool Write(std::string_view line)
{
	Mock.Output.emplace_back(line);
	return(true);
}


void Start(CloudClass & cloud)
{
	Mock = {};
	cloud.Start(100);
	Check(Mock.Output == std::vector<std::string>{"READY " + std::string(LOCAL_ID)}, "ready");
	Check(!Mock.Queries && !Mock.Transfers && !Mock.Awards && !Mock.Ingests, "no automatic access");
}


ReadResult Read(std::string_view data, EOS_Bool last)
{
	EOS_PlayerDataStorage_ReadFileDataCallbackInfo info{Mock.Session, Mock.WrongUser ? OTHER : LOCAL, Mock.ExpectedFile.c_str(),
		Mock.Size, last, static_cast<std::uint32_t>(data.size()), data.data()};
	return(Mock.Reader(&info));
}


void End_Read(Result result)
{
	EOS_PlayerDataStorage_ReadFileCallbackInfo info{result, Mock.Session, LOCAL, Mock.ExpectedFile.c_str()};
	Mock.EndRead(&info);
}


void End_Write(Result result)
{
	EOS_PlayerDataStorage_WriteFileCallbackInfo info{result, Mock.Session, LOCAL, Mock.ExpectedFile.c_str()};
	Mock.EndWrite(&info);
}


std::string Hex_Utf8(std::string_view text)
{
	constexpr std::string_view HEX = "0123456789abcdef";
	std::string out;
	out.reserve(text.size() * 2);
	for (unsigned char ch : text) {
		out.push_back(HEX[ch >> 4]);
		out.push_back(HEX[ch & 15]);
	}
	return(out);
}

}


EOS_Bool EOS_CALL EOS_EResult_IsOperationComplete(Result result)
{
	return(result == Result::EOS_OperationWillRetry ? EOS_FALSE : EOS_TRUE);
}


void EOS_CALL EOS_Connect_CreateDeviceId(EOS_HConnect, EOS_Connect_CreateDeviceIdOptions const *, void * context, EOS_Connect_OnCreateDeviceIdCallback done)
{
	if (Mock.Waiting) return;
	EOS_Connect_CreateDeviceIdCallbackInfo info{Result::EOS_DuplicateNotAllowed, context};
	done(&info);
}


void EOS_CALL EOS_Connect_Login(EOS_HConnect, EOS_Connect_LoginOptions const * login, void * context, EOS_Connect_OnLoginCallback done)
{
	if (login->Credentials->Type == EOS_EExternalCredentialType::EOS_ECT_EPIC_ID_TOKEN) {
		Check(std::strcmp(login->Credentials->Token, "jwt") == 0, "account token");
		EOS_Connect_LoginCallbackInfo info{Mock.KnownAccount ? Result::EOS_Success : Result::EOS_InvalidUser, context,
			Mock.KnownAccount ? LOCAL : nullptr, Mock.KnownAccount ? nullptr : TOKEN};
		return(done(&info));
	}
	++Mock.DeviceLogins;
	Check(login->Credentials->Type == EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN && !login->Credentials->Token
		&& std::strcmp(login->UserLoginInfo->DisplayName, "Player") == 0, "generic device login");
	EOS_Connect_LoginCallbackInfo info{Result::EOS_Success, context, LOCAL, nullptr};
	done(&info);
}


void EOS_CALL EOS_Connect_CreateUser(EOS_HConnect, EOS_Connect_CreateUserOptions const *, void *, EOS_Connect_OnCreateUserCallback)
{
	Check(false, "existing user");
}


void EOS_CALL EOS_Connect_LinkAccount(EOS_HConnect, EOS_Connect_LinkAccountOptions const * options, void * context, EOS_Connect_OnLinkAccountCallback done)
{
	++Mock.Links;
	Check(options->LocalUserId == LOCAL && options->ContinuanceToken == TOKEN, "account joins this device's player");
	EOS_Connect_LinkAccountCallbackInfo info{Mock.Link, context, LOCAL};
	done(&info);
}


void EOS_CALL EOS_Auth_Login(EOS_HAuth, EOS_Auth_LoginOptions const * options, void * context, EOS_Auth_OnLoginCallback done)
{
	auto const type = options->Credentials->Type;
	Mock.Logins.push_back(type);
	Check(options->ScopeFlags == (EOS_EAuthScopeFlags::EOS_AS_BasicProfile | EOS_EAuthScopeFlags::EOS_AS_FriendsList
		| EOS_EAuthScopeFlags::EOS_AS_Presence | EOS_EAuthScopeFlags::EOS_AS_Country), "all four account scopes are requested");
	EOS_Auth_LoginCallbackInfo info{};
	info.ResultCode = type == EOS_ELoginCredentialType::EOS_LCT_AccountPortal ? Mock.Portal : Mock.Remembered;
	info.ClientData = context;
	info.LocalUserId = EPIC;
	done(&info);
}


void EOS_CALL EOS_Auth_DeletePersistentAuth(EOS_HAuth, EOS_Auth_DeletePersistentAuthOptions const *, void * context, EOS_Auth_OnDeletePersistentAuthCallback done)
{
	++Mock.Forgets;
	EOS_Auth_DeletePersistentAuthCallbackInfo info{Result::EOS_Success, context};
	done(&info);
}


Result EOS_CALL EOS_Auth_CopyIdToken(EOS_HAuth, EOS_Auth_CopyIdTokenOptions const * options, EOS_Auth_IdToken ** token)
{
	Check(options->AccountId == EPIC, "token of the signed-in account");
	*token = new EOS_Auth_IdToken{EOS_AUTH_IDTOKEN_API_LATEST, EPIC, "jwt"};
	return(Result::EOS_Success);
}


void EOS_CALL EOS_Auth_IdToken_Release(EOS_Auth_IdToken * token)
{
	delete token;
}


char const * EOS_CALL EOS_EResult_ToString(Result)
{
	return("EOS_Test");
}


EOS_ELoginStatus EOS_CALL EOS_Connect_GetLoginStatus(EOS_HConnect, EOS_ProductUserId)
{
	return(Mock.LoggedOut ? EOS_ELoginStatus::EOS_LS_NotLoggedIn : EOS_ELoginStatus::EOS_LS_LoggedIn);
}


Result EOS_CALL EOS_ProductUserId_ToString(EOS_ProductUserId id, char * text, int32_t * size)
{
	if (id != LOCAL || *size < 33) return(Result::EOS_InvalidUser);
	std::memcpy(text, LOCAL_ID, 33);
	*size = 33;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_PlayerDataStorage_QueryFile(EOS_HPlayerDataStorage, EOS_PlayerDataStorage_QueryFileOptions const * options,
	void * context, EOS_PlayerDataStorage_OnQueryFileCompleteCallback done)
{
	++Mock.Queries;
	Check(options->LocalUserId == LOCAL && Mock.ExpectedFile == options->Filename, "query expected file");
	EOS_PlayerDataStorage_QueryFileCallbackInfo info{Mock.Query, context, Mock.WrongUser ? OTHER : LOCAL};
	done(&info);
}


Result EOS_CALL EOS_PlayerDataStorage_CopyFileMetadataByFilename(EOS_HPlayerDataStorage,
	EOS_PlayerDataStorage_CopyFileMetadataByFilenameOptions const * options, EOS_PlayerDataStorage_FileMetadata ** meta)
{
	Check(options->LocalUserId == LOCAL && Mock.ExpectedFile == options->Filename, "expected metadata");
	*meta = new EOS_PlayerDataStorage_FileMetadata{};
	(*meta)->UnencryptedDataSizeBytes = Mock.Size;
	(*meta)->Filename = Mock.ExpectedFile.c_str();
	return(Result::EOS_Success);
}


void EOS_CALL EOS_PlayerDataStorage_FileMetadata_Release(EOS_PlayerDataStorage_FileMetadata * meta)
{
	delete meta;
}


void EOS_CALL EOS_PlayerDataStorage_DeleteFile(EOS_HPlayerDataStorage, EOS_PlayerDataStorage_DeleteFileOptions const * options,
	void * context, EOS_PlayerDataStorage_OnDeleteFileCompleteCallback done)
{
	++Mock.Deletes;
	Check(options->LocalUserId == LOCAL && Mock.ExpectedFile == options->Filename, "delete expected file");
	EOS_PlayerDataStorage_DeleteFileCallbackInfo info{Mock.Delete, context, Mock.WrongUser ? OTHER : LOCAL};
	done(&info);
}


Request EOS_CALL EOS_PlayerDataStorage_ReadFile(EOS_HPlayerDataStorage, EOS_PlayerDataStorage_ReadFileOptions const * options,
	void * context, EOS_PlayerDataStorage_OnReadFileCompleteCallback done)
{
	++Mock.Transfers;
	Check(options->LocalUserId == LOCAL && Mock.ExpectedFile == options->Filename, "read expected file");
	Mock.Session = context;
	Mock.Reader = options->ReadFileDataCallback;
	Mock.EndRead = done;
	return(HANDLE);
}


Request EOS_CALL EOS_PlayerDataStorage_WriteFile(EOS_HPlayerDataStorage, EOS_PlayerDataStorage_WriteFileOptions const * options,
	void * context, EOS_PlayerDataStorage_OnWriteFileCompleteCallback done)
{
	++Mock.Transfers;
	Check(options->LocalUserId == LOCAL && Mock.ExpectedFile == options->Filename, "write expected file");
	Mock.Session = context;
	Mock.Writer = options->WriteFileDataCallback;
	Mock.EndWrite = done;
	return(HANDLE);
}


Result EOS_CALL EOS_PlayerDataStorageFileTransferRequest_CancelRequest(Request request)
{
	Check(request == HANDLE, "cancel handle");
	++Mock.Cancelled;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_PlayerDataStorageFileTransferRequest_Release(Request request)
{
	Check(request == HANDLE, "release handle");
	++Mock.Released;
}


void EOS_CALL EOS_Achievements_UnlockAchievements(EOS_HAchievements, EOS_Achievements_UnlockAchievementsOptions const * options,
	void * context, EOS_Achievements_OnUnlockAchievementsCompleteCallback done)
{
	++Mock.Awards;
	Check(options->UserId == LOCAL && options->AchievementsCount == 2 && !std::strcmp(options->AchievementIds[0], "ACH_A1")
		&& !std::strcmp(options->AchievementIds[1], "ACH_B_2"), "achievement batch only for local account");
	EOS_Achievements_OnUnlockAchievementsCompleteCallbackInfo info{Mock.Upload, context, Mock.WrongUser ? OTHER : LOCAL, 0};
	done(&info);
}


void EOS_CALL EOS_Stats_IngestStat(EOS_HStats, EOS_Stats_IngestStatOptions const * options, void * context, EOS_Stats_OnIngestStatCompleteCallback done)
{
	++Mock.Ingests;
	constexpr std::array names{"OPENTS_PLAYED", "OPENTS_WINS", "OPENTS_KILLS", "OPENTS_GDI_WINS", "OPENTS_NOD_WINS"};
	constexpr std::array values{10, 4, 2147483647, 4, 0};
	Check(options->LocalUserId == LOCAL && options->TargetUserId == LOCAL && options->StatsCount == names.size(), "stats only for local account");
	for (std::size_t i = 0; i < options->StatsCount && i < names.size(); ++i) {
		Check(!std::strcmp(options->Stats[i].StatName, names[i]) && options->Stats[i].IngestAmount == values[i], "stat order and value");
	}
	EOS_Stats_IngestStatCompleteCallbackInfo info{Mock.Upload, context, LOCAL, Mock.WrongUser ? OTHER : LOCAL};
	done(&info);
}


int main(void)
{
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		Mock.Query = Result::EOS_NotFound;
		cloud.Feed("RE");
		Check(!Mock.Queries, "wait for full line");
		cloud.Feed("AD\n");
		Check(Mock.Output.back() == "EMPTY" && !Mock.Transfers, "confirmed missing file");
		cloud.Tick(180100);
		cloud.Feed("READ\n");
		Check(cloud.Running() && Mock.Queries == 2 && Mock.Output.back() == "EMPTY", "review lasts through a three-minute pause");
		Mock.Query = Result::EOS_Success;
		cloud.Feed("WRITE 00afff\n");
		std::uint32_t count = 0;
		std::array<unsigned char, 2> data{};
		EOS_PlayerDataStorage_WriteFileDataCallbackInfo info{Mock.Session, LOCAL, FILE_NAME, 2};
		Check(Mock.Writer(&info, data.data(), &count) == WriteResult::EOS_WR_ContinueWriting && count == 2 && data[0] == 0 && data[1] == 0xaf, "write first");
		Check(Mock.Writer(&info, data.data(), &count) == WriteResult::EOS_WR_CompleteRequest && count == 1 && data[0] == 0xff, "write last");
		End_Write(Result::EOS_OperationWillRetry);
		Check(Mock.Output.back() == "EMPTY" && !Mock.Released, "retry does not report success");
		End_Write(Result::EOS_Success);
		Check(Mock.Output.back() == "SAVED" && Mock.Released == 1, "saved");
		cloud.Feed("READ\n");
		Check(Read(std::string_view("\0\xaf", 2), EOS_FALSE) == ReadResult::EOS_RR_ContinueReading, "first chunk");
		Check(Read("\xff", EOS_TRUE) == ReadResult::EOS_RR_ContinueReading, "final chunk");
		End_Read(Result::EOS_Success);
		Check(Mock.Output.back() == "PROFILE 00afff" && Mock.Released == 2, "read complete");
		cloud.Feed("UNLOCK ACH_A1 ACH_B_2\n");
		Check(Mock.Output.back() == "UNLOCKED", "already unlocked");
		Mock.Upload = Result::EOS_NoChange;
		cloud.Feed("UNLOCK ACH_A1 ACH_B_2\n");
		Check(Mock.Output.back() == "UNLOCKED" && Mock.Awards == 2, "unchanged batch");
		Mock.Upload = Result::EOS_Success;
		cloud.Feed("STATS 10 4 2147483647 4 0\n");
		Check(Mock.Output.back() == "STORED" && Mock.Ingests == 1, "ingested");
		cloud.Feed("STOP\nWRITE 00\n");
		Check(!cloud.Running() && !cloud.Failed() && Mock.Transfers == 2, "stop");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		Mock.Size = 16384;
		cloud.Feed("READ\n");
		Read(std::string(16384, '\x11'), EOS_TRUE);
		End_Read(Result::EOS_Success);
		Check(Mock.Output.back() == "PROFILE " + std::string(32768, '1'), "largest file");
		cloud.Feed("WRITE " + std::string(32768, '1') + "\nSTOP\n");
		Check(Mock.Transfers == 2 && !cloud.Failed(), "largest write accepted");
	}
	Check(Mock.Cancelled == 1 && Mock.Released == 2, "cancel unfinished transfer on stop");
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Tick(210099);
		Check(cloud.Running(), "idle before timeout");
		cloud.Tick(210100);
		cloud.Tick(300000);
		Check(cloud.Failed() && Mock.Output.size() == 2 && Mock.Output.back() == "ERROR LOST", "idle timeout emits one error");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Mock = {};
		Mock.Waiting = true;
		cloud.Start(100);
		cloud.Tick(60100);
		Check(cloud.Failed() && Mock.Output == std::vector<std::string>{"ERROR LOGIN"}, "login deadline");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Feed("READ\nSTOP\n");
		End_Read(Result::EOS_NotFound);
		Check(!cloud.Running() && !cloud.Failed() && Mock.Output.size() == 1, "stop discards late replies");
	}
	for (int test = 0; test < 8; ++test) {
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		if (test == 0) Mock.Query = Result::EOS_AccessDenied;
		if (test == 1) Mock.Size = 16385;
		if (test == 2) Mock.Size = 0;
		if (test == 3) Mock.WrongUser = true;
		cloud.Feed("READ\n");
		if (test == 4) End_Read(Result::EOS_NotFound);
		if (test == 5) {
			Read("xy", EOS_TRUE);
			End_Read(Result::EOS_Success);
		}
		if (test == 6) Read("xxxx", EOS_TRUE);
		if (test == 7) {
			Mock.WrongUser = true;
			Read("xxx", EOS_TRUE);
		}
		cloud.Feed("WRITE 00\n");
		Check(cloud.Failed() && Mock.Output.size() == 2 && Mock.Output.back() == "ERROR STORAGE" && !Mock.Writer, "no replacement on read failure");
	}
	for (std::string_view line : {"READ", "READ\r\n", "WRITE XYZ\n", "WRITE 0\n", "WRITE 00A0\n", "UNLOCK \n", "UNLOCK ACH_bad\n",
		"UNLOCK ACH_A ACH_A\n", "UNLOCK ACH_1  ACH_2\n", "STATS 0 0 0 0\n", "STATS -1 0 0 0 0\n", "STATS 0 0 2147483648 0 0\n",
		"STATS 0 0 0 0 0 0\n", "PAIR any\n", "READ ../file\n"}) {
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Feed(line);
		if (line == "READ") cloud.Feed("X\n");
		Check(cloud.Failed() && Mock.Output.back() == "ERROR PROTOCOL" && !Mock.Queries && !Mock.Transfers && !Mock.Awards && !Mock.Ingests, "reject malformed commands");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Feed("WRITE " + std::string(32769, '0'));
		Check(cloud.Failed() && !Mock.Transfers, "oversized write");
	}
	for (bool user : {false, true}) {
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		Mock.WrongUser = user;
		if (!user) Mock.Upload = Result::EOS_AccessDenied;
		cloud.Feed("UNLOCK ACH_A1 ACH_B_2\n");
		Check(cloud.Failed() && Mock.Output.back() == "ERROR UNLOCK", "reject wrong player or denied achievement");
		CloudClass stats(nullptr, nullptr, nullptr, nullptr, Write);
		Start(stats);
		Mock.WrongUser = user;
		if (!user) Mock.Upload = Result::EOS_AccessDenied;
		stats.Feed("STATS 10 4 2147483647 4 0\n");
		Check(stats.Failed() && Mock.Output.back() == "ERROR STATS", "reject wrong player or denied stat");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Feed("READ\nSTATS 10 4 2147483647 4 0\n");
		Check(cloud.Failed() && !Mock.Ingests, "single pending command");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Feed("WRITE 00\n");
		cloud.Tick(60100);
		End_Write(Result::EOS_Success);
		Check(cloud.Failed() && Mock.Output.back() == "ERROR LOST", "operation timeout and late completion");
	}
	{
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		Mock.LoggedOut = true;
		cloud.Feed("WRITE 00\n");
		Check(cloud.Failed() && !Mock.Transfers && Mock.Output.back() == "ERROR LOGIN", "logout before upload");
	}
	// Disk-backed save file UPLOAD / DOWNLOAD / MISSING round-trip and validation.
	{
		namespace fs = std::filesystem;
		fs::path const dir = fs::temp_directory_path() / "OpenTSCloudDiskTest";
		std::error_code ec;
		fs::create_directories(dir, ec);
		fs::path const src = dir / "SAVE0001.SAV";
		fs::path const dst = dir / "RESTORED.SAV";
		fs::remove(src, ec);
		fs::remove(dst, ec);
		{
			std::ofstream out(src, std::ios::binary);
			out << "SavePayload12345";
		}
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		Mock.ExpectedFile = "S_SAVE0001.SAV";
		auto const src_utf8 = src.u8string();
		std::string const src_str(reinterpret_cast<char const *>(src_utf8.data()), src_utf8.size());
		cloud.Feed("UPLOAD S_SAVE0001.SAV " + Hex_Utf8(src_str) + "\n");
		std::string uploaded;
		std::array<unsigned char, 8> chunk{};
		EOS_PlayerDataStorage_WriteFileDataCallbackInfo winfo{Mock.Session, LOCAL, Mock.ExpectedFile.c_str(), static_cast<std::uint32_t>(chunk.size())};
		for (;;) {
			std::uint32_t count = 0;
			auto const res = Mock.Writer(&winfo, chunk.data(), &count);
			uploaded.append(reinterpret_cast<char const *>(chunk.data()), count);
			if (res == WriteResult::EOS_WR_CompleteRequest) break;
			Check(res == WriteResult::EOS_WR_ContinueWriting, "upload continue");
		}
		End_Write(Result::EOS_Success);
		Check(uploaded == "SavePayload12345" && Mock.Output.back() == "UPLOADED 16", "disk upload round-trip");

		Mock.ExpectedFile = "OpenTSSavesV1.dat";
		Mock.Query = Result::EOS_NotFound;
		auto const dst_utf8 = dst.u8string();
		std::string const dst_str(reinterpret_cast<char const *>(dst_utf8.data()), dst_utf8.size());
		cloud.Feed("DOWNLOAD OpenTSSavesV1.dat " + Hex_Utf8(dst_str) + "\n");
		Check(cloud.Running() && Mock.Output.back() == "MISSING", "missing manifest stays ready");

		Mock.ExpectedFile = "S_SAVE0001.SAV";
		Mock.Query = Result::EOS_Success;
		Mock.Size = static_cast<std::uint32_t>(uploaded.size());
		cloud.Feed("DOWNLOAD S_SAVE0001.SAV " + Hex_Utf8(dst_str) + "\n");
		Check(Read(std::string_view(uploaded).substr(0, 6), EOS_FALSE) == ReadResult::EOS_RR_ContinueReading, "disk download chunk 1");
		Check(Read(std::string_view(uploaded).substr(6), EOS_TRUE) == ReadResult::EOS_RR_ContinueReading, "disk download chunk 2");
		End_Read(Result::EOS_Success);
		Check(Mock.Output.back() == "DOWNLOADED", "disk download complete");
		std::ifstream in(dst, std::ios::binary);
		std::string restored((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		in.close();
		Check(restored == "SavePayload12345", "restored file matches");

		// A compressible save travels packed and comes back byte for byte. Damage never replaces the local file.
		std::string big;
		for (int i = 0; i < 40000; ++i) big += "cell" + std::to_string(i % 97);
		{
			std::ofstream out(src, std::ios::binary | std::ios::trunc);
			out << big;
		}
		cloud.Feed("UPLOAD S_SAVE0001.SAV " + Hex_Utf8(src_str) + "\n");
		winfo.ClientData = Mock.Session;
		uploaded.clear();
		for (;;) {
			std::uint32_t count = 0;
			auto const res = Mock.Writer(&winfo, chunk.data(), &count);
			uploaded.append(reinterpret_cast<char const *>(chunk.data()), count);
			if (res != WriteResult::EOS_WR_ContinueWriting) break;
		}
		End_Write(Result::EOS_Success);
		Check(uploaded.starts_with("OTSPACK1") && uploaded.size() * 4 < big.size()
			&& Mock.Output.back() == "UPLOADED " + std::to_string(uploaded.size()), "packed upload reports its stored size");
		auto fetch = [&](std::string const & stored) {
			Mock.Size = static_cast<std::uint32_t>(stored.size());
			cloud.Feed("DOWNLOAD S_SAVE0001.SAV " + Hex_Utf8(dst_str) + "\n");
			Read(stored, EOS_TRUE);
			End_Read(Result::EOS_Success);
			std::ifstream file(dst, std::ios::binary);
			return(std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()));
		};
		Check(fetch(uploaded) == big && Mock.Output.back() == "DOWNLOADED", "packed round-trip");

		cloud.Feed("DELETE S_SAVE0001.SAV\n");
		Check(cloud.Running() && Mock.Deletes == 1 && Mock.Output.back() == "DELETED", "delete");
		Mock.Delete = Result::EOS_NotFound;
		cloud.Feed("DELETE S_SAVE0001.SAV\n");
		Check(cloud.Running() && Mock.Output.back() == "DELETED", "delete of an absent file");
		Mock.Delete = Result::EOS_AccessDenied;
		cloud.Feed("DELETE S_SAVE0001.SAV\n");
		Check(cloud.Running() && Mock.Output.back() == "KEPT", "refused delete keeps the session");

		std::string oversized = uploaded;
		oversized[11] = '\x7f';
		CloudClass wrong(nullptr, nullptr, nullptr, nullptr, Write);
		Check(fetch(uploaded.substr(0, uploaded.size() / 2)) == big && cloud.Failed() && Mock.Output.back() == "ERROR STORAGE", "truncated pack rejected");
		Start(wrong);
		Mock.ExpectedFile = "S_SAVE0001.SAV";
		Mock.Size = static_cast<std::uint32_t>(oversized.size());
		wrong.Feed("DOWNLOAD S_SAVE0001.SAV " + Hex_Utf8(dst_str) + "\n");
		Read(oversized, EOS_TRUE);
		End_Read(Result::EOS_Success);
		Check(wrong.Failed() && Mock.Output.back() == "ERROR STORAGE", "pack with an impossible size rejected");
		fs::remove_all(dir, ec);
	}
	for (std::string_view bad : {
		"UPLOAD OpenTSCommanderV1.dat 61\n",
		"UPLOAD S_../evil.SAV 61\n",
		"UPLOAD S_BAD.EXE 61\n",
		"DOWNLOAD NO_PREFIX.SAV 61\n",
		"DOWNLOAD S_SAVE.SAV zz\n",
		"DOWNLOAD S_SAVE.SAV 6100\n",
		"DELETE OpenTSSavesV1.dat\n",
		"DELETE OpenTSCommanderV1.dat\n",
		"DELETE S_../evil.SAV\n"
	}) {
		CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write);
		Start(cloud);
		cloud.Feed(bad);
		Check(cloud.Failed() && Mock.Output.back() == "ERROR PROTOCOL" && !Mock.Queries && !Mock.Transfers && !Mock.Deletes, "reject invalid disk command");
	}
	{
		using enum EOS_ELoginCredentialType;
		std::string const ready = std::string("READY ") + LOCAL_ID;
		auto sign_in = [&](AskType ask, auto setup) {
			Mock = {};
			setup();
			CloudClass cloud(nullptr, nullptr, nullptr, nullptr, Write, AUTH, ask);
			cloud.Start(0);
			return(Mock.Output);
		};
		using Lines = std::vector<std::string>;
		Check(sign_in(AskType::NEVER, [] {}) == Lines{ready} && Mock.Logins == std::vector{EOS_LCT_PersistentAuth} && Mock.DeviceLogins == 1,
			"old link keeps working without a browser");
		Check(sign_in(AskType::NEVER, [] {Mock.Remembered = Result::EOS_Success; Mock.KnownAccount = true;}) == Lines{ready + " EPIC"}
			&& Mock.DeviceLogins == 0, "remembered account");
		Check(sign_in(AskType::NEVER, [] {Mock.Remembered = Result::EOS_Success;}) == Lines{ready} && !Mock.Links, "nothing is linked unasked");
		Check(sign_in(AskType::ALWAYS, [] {Mock.Remembered = Result::EOS_Success;}) == Lines{"SIGNIN", ready + " EPIC"}
			&& Mock.Logins == std::vector{EOS_LCT_AccountPortal} && Mock.Links == 1, "new account joins the device's backup");
		Check(sign_in(AskType::ALWAYS, [] {Mock.KnownAccount = true;}) == Lines{"SIGNIN", ready + " EPIC"} && !Mock.Links && !Mock.DeviceLogins,
			"known account opens its backup on a new PC");
		Check(sign_in(AskType::IF_NEEDED, [] {Mock.Remembered = Result::EOS_Success; Mock.KnownAccount = true;}) == Lines{ready + " EPIC"},
			"second sign-in needs no browser");
		Check(sign_in(AskType::IF_NEEDED, [] {Mock.KnownAccount = true;}) == Lines{"SIGNIN", ready + " EPIC"}, "browser when nothing is remembered");
		Check(sign_in(AskType::ALWAYS, [] {Mock.Portal = Result::EOS_Canceled;}) == Lines{"SIGNIN", "ERROR SIGNIN EOS_Test"}
			&& !Mock.DeviceLogins, "cancelled sign-in");
		Check(sign_in(AskType::ALWAYS, [] {Mock.Link = Result::EOS_InvalidUser;}) == Lines{"SIGNIN", "ERROR LINK EOS_Test"}, "refused link");

		Mock = {};
		Mock.KnownAccount = true;
		CloudClass key(nullptr, nullptr, nullptr, nullptr, Write, AUTH, AskType::ALWAYS, "OpenTSKeyV1.dat");
		key.Start(0);
		key.Tick(599'000);
		Check(key.Running(), "waits for the player to return");
		Mock.ExpectedFile = "OpenTSKeyV1.dat";
		Mock.Query = Result::EOS_NotFound;
		key.Feed("READ\n");
		Check(Mock.Output.back() == "EMPTY" && Mock.Queries == 1, "key file has its own name");
		key.Feed("FORGET\n");
		Check(Mock.Output.back() == "FORGOTTEN" && Mock.Forgets == 1 && key.Running(), "account forgotten");
	}
	return(Failures == 0 ? 0 : 1);
}
