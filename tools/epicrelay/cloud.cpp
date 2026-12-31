#include "cloud.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <compressapi.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstring>

namespace {

using Result = EOS_EResult;
using ReadResult = EOS_PlayerDataStorage_EReadResult;
using WriteResult = EOS_PlayerDataStorage_EWriteResult;
constexpr char FILE_NAME[] = "OpenTSCommanderV1.dat";
constexpr char SAVES_MANIFEST[] = "OpenTSSavesV1.dat";
constexpr std::uint32_t MAX_SIZE = 16384;
constexpr std::uint32_t MAX_FILE_SIZE = 32u * 1024u * 1024u;
constexpr std::uint32_t FILE_CHUNK = 256u * 1024u;
constexpr std::size_t MAX_PATH_HEX = 4096;
constexpr std::uint64_t TIMEOUT = 60'000;
constexpr std::uint64_t ASK_TIMEOUT = 600'000;	// The player signs in in a browser.
// The game allows three minutes to review a record before requesting a fresh copy.
constexpr std::uint64_t IDLE_TIMEOUT = 210'000;
constexpr std::string_view HEX = "0123456789abcdef";
// A packed save is this tag, the original size as a little-endian u32 and an MSZIP buffer.
constexpr std::string_view PACK_TAG = "OTSPACK1";
constexpr std::size_t PACK_HEADER = PACK_TAG.size() + sizeof(std::uint32_t);


template <typename Info>
CloudClass & Owner(Info const * info)
{
	return(*static_cast<CloudClass *>(info->ClientData));
}


template <typename Consume>
bool Each_Field(std::string_view text, Consume consume)
{
	for (;;) {
		auto const end = text.find(' ');
		if (text.empty() || !end || !consume(text.substr(0, end))) return(false);
		if (end == text.npos) return(true);
		text.remove_prefix(end + 1);
	}
}


bool Ends_With_CI(std::string_view text, std::string_view suffix)
{
	if (text.size() < suffix.size()) return(false);
	auto const tail = text.substr(text.size() - suffix.size());
	for (std::size_t i = 0; i < suffix.size(); ++i) {
		if (std::toupper(static_cast<unsigned char>(tail[i])) != std::toupper(static_cast<unsigned char>(suffix[i]))) {
			return(false);
		}
	}
	return(true);
}


bool Valid_Cloud_Name(std::string_view name)
{
	if (name == SAVES_MANIFEST) return(true);
	if (name.size() < 7 || name.size() > 60 || !name.starts_with("S_")) return(false);
	if (name.find("..") != name.npos) return(false);
	for (char ch : name.substr(2)) {
		bool const ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
			|| (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-';
		if (!ok) return(false);
	}
	return(Ends_With_CI(name, ".SAV") || Ends_With_CI(name, ".PRV") || Ends_With_CI(name, ".SED"));
}


bool Decode_Path(std::string_view hex, std::wstring & out)
{
	if (hex.size() < 2 || hex.size() > MAX_PATH_HEX || (hex.size() % 2) != 0) return(false);
	std::string utf8;
	utf8.reserve(hex.size() / 2);
	for (std::size_t i = 0; i < hex.size(); i += 2) {
		auto const high = HEX.find(hex[i]);
		auto const low = HEX.find(hex[i + 1]);
		if (high == HEX.npos || low == HEX.npos) return(false);
		char const byte = static_cast<char>(high * 16 + low);
		if (byte == '\0') return(false);
		utf8.push_back(byte);
	}
	int const wide = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	if (wide <= 0) return(false);
	out.resize(static_cast<std::size_t>(wide));
	return(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), out.data(), wide) == wide);
}


bool Read_Local_File(std::wstring const & path, std::vector<std::uint8_t> & out)
{
	HANDLE const file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (file == INVALID_HANDLE_VALUE) return(false);
	LARGE_INTEGER size{};
	bool ok = GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= static_cast<LONGLONG>(MAX_FILE_SIZE);
	if (ok) {
		out.resize(static_cast<std::size_t>(size.QuadPart));
		std::size_t done = 0;
		while (done < out.size()) {
			DWORD const chunk = static_cast<DWORD>(std::min<std::size_t>(out.size() - done, 1024u * 1024u));
			DWORD got = 0;
			if (!ReadFile(file, out.data() + done, chunk, &got, nullptr) || !got) {
				ok = false;
				break;
			}
			done += got;
		}
	}
	CloseHandle(file);
	if (!ok) out.clear();
	return(ok);
}


// Leaves the data alone when packing would not make it smaller.
void Pack(std::vector<std::uint8_t> & data)
{
	if (data.size() <= PACK_HEADER) return;
	COMPRESSOR_HANDLE codec = nullptr;
	if (!CreateCompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &codec)) return;
	std::vector<std::uint8_t> out(data.size());
	SIZE_T packed = 0;
	bool const ok = Compress(codec, data.data(), data.size(), out.data() + PACK_HEADER, out.size() - PACK_HEADER, &packed) != FALSE;
	CloseCompressor(codec);
	if (!ok || PACK_HEADER + packed >= data.size()) return;
	std::uint32_t const size = static_cast<std::uint32_t>(data.size());
	std::memcpy(out.data(), PACK_TAG.data(), PACK_TAG.size());
	std::memcpy(out.data() + PACK_TAG.size(), &size, sizeof(size));
	out.resize(PACK_HEADER + packed);
	data = std::move(out);
}


// Saves uploaded before packing existed have no tag and pass through unchanged.
bool Unpack(std::vector<std::uint8_t> & data)
{
	if (data.size() <= PACK_HEADER || std::memcmp(data.data(), PACK_TAG.data(), PACK_TAG.size()) != 0) return(true);
	std::uint32_t size = 0;
	std::memcpy(&size, data.data() + PACK_TAG.size(), sizeof(size));
	if (!size || size > MAX_FILE_SIZE) return(false);
	DECOMPRESSOR_HANDLE codec = nullptr;
	if (!CreateDecompressor(COMPRESS_ALGORITHM_MSZIP, nullptr, &codec)) return(false);
	std::vector<std::uint8_t> out(size);
	SIZE_T unpacked = 0;
	bool const ok = Decompress(codec, data.data() + PACK_HEADER, data.size() - PACK_HEADER, out.data(), out.size(), &unpacked) != FALSE;
	CloseDecompressor(codec);
	if (!ok || unpacked != size) return(false);
	data = std::move(out);
	return(true);
}


bool Write_Local_File(std::wstring const & path, std::vector<std::uint8_t> const & data)
{
	std::wstring const temp = path + L".tmp";
	HANDLE const file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return(false);
	bool ok = true;
	std::size_t done = 0;
	while (done < data.size()) {
		DWORD const chunk = static_cast<DWORD>(std::min<std::size_t>(data.size() - done, 1024u * 1024u));
		DWORD wrote = 0;
		if (!WriteFile(file, data.data() + done, chunk, &wrote, nullptr) || wrote != chunk) {
			ok = false;
			break;
		}
		done += wrote;
	}
	if (ok && !FlushFileBuffers(file)) ok = false;
	CloseHandle(file);
	if (!ok || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		DeleteFileW(temp.c_str());
		return(false);
	}
	return(true);
}

}


CloudClass::CloudClass(EOS_HConnect connect, EOS_HPlayerDataStorage storage, EOS_HAchievements achievements, EOS_HStats stats, WriteType write,
	EOS_HAuth auth, AskType ask, char const * record) :
	AccountLoginClass(connect, auth, ask),
	Storage(storage),
	Achievements(achievements),
	Stats(stats),
	Write(write),
	Record(record ? record : FILE_NAME),
	ActiveFile(Record)
{
}


CloudClass::~CloudClass(void)
{
	State = Phase::STOPPED;
	if (Transfer) {
		EOS_PlayerDataStorageFileTransferRequest_CancelRequest(Transfer);
		EOS_PlayerDataStorageFileTransferRequest_Release(Transfer);
	}
}


void CloudClass::Reset_Transfer_State(void)
{
	Bytes.clear();
	LocalPath.clear();
	ActiveFile = Record;
	DiskMode = false;
	Expected = 0;
	LastChunk = false;
	Offset = 0;
}


void CloudClass::Start(std::uint64_t now)
{
	Now = now;
	Deadline = now + TIMEOUT;
	Start_Account();
}


void CloudClass::Asking(void)
{
	Deadline = Now + ASK_TIMEOUT;
	if (!Write("SIGNIN")) State = Phase::STOPPED;
}


void CloudClass::Signed_In(std::string const & name, bool account)
{
	if (!Local) return(Fail("ERROR LOGIN"));
	Reply("READY " + name + (account ? " EPIC" : ""));
	// The game's menu is paused until the player comes back from the browser.
	if (account) Deadline = Now + ASK_TIMEOUT;
}


void CloudClass::Fail(std::string_view message)
{
	if (!Running()) return;
	Reset_Transfer_State();
	State = Phase::FAILED;
	Write(message);
}


void CloudClass::Reply(std::string_view message)
{
	State = Write(message) ? Phase::READY : Phase::STOPPED;
	Deadline = Now + IDLE_TIMEOUT;
}


void CloudClass::Tick(std::uint64_t now)
{
	if (!Running()) return;
	Now = now;
	if (Local && EOS_Connect_GetLoginStatus(Connect, Local) != EOS_ELoginStatus::EOS_LS_LoggedIn) return(Fail("ERROR LOGIN"));
	if (now >= Deadline) Fail(State == Phase::LOGIN ? "ERROR LOGIN" : "ERROR LOST");
}


void CloudClass::Feed(std::string_view bytes)
{
	for (char const ch : bytes) {
		if (!Running()) return;
		if (ch == '\n') {
			Command(Input);
			Input.clear();
		} else if (ch < ' ' || ch > '~' || Input.size() >= 6 + 2 * MAX_SIZE) {
			Fail("ERROR PROTOCOL");
		} else {
			Input.push_back(ch);
		}
	}
}


void CloudClass::Command(std::string_view line)
{
	if (line == "STOP") {
		State = Phase::STOPPED;
		return;
	}
	if (State != Phase::READY) return(Fail("ERROR PROTOCOL"));
	if (EOS_Connect_GetLoginStatus(Connect, Local) != EOS_ELoginStatus::EOS_LS_LoggedIn) return(Fail("ERROR LOGIN"));
	Deadline = Now + TIMEOUT;
	if (line == "FORGET") {
		State = Phase::FORGETTING;
		Forget_Account();
	} else if (line == "READ") {
		Reset_Transfer_State();
		State = Phase::QUERY;
		EOS_PlayerDataStorage_QueryFileOptions options{EOS_PLAYERDATASTORAGE_QUERYFILE_API_LATEST, Local, ActiveFile.c_str()};
		EOS_PlayerDataStorage_QueryFile(Storage, &options, this, Queried);
	} else if (line.starts_with("WRITE ")) {
		Save(line.substr(6));
	} else if (line.starts_with("UPLOAD ")) {
		Upload(line.substr(7));
	} else if (line.starts_with("DOWNLOAD ")) {
		Download(line.substr(9));
	} else if (line.starts_with("DELETE ")) {
		Erase(line.substr(7));
	} else if (line.starts_with("UNLOCK ")) {
		Unlock(line.substr(7));
	} else if (line.starts_with("STATS ")) {
		Ingest(line.substr(6));
	} else {
		Fail("ERROR PROTOCOL");
	}
}


void CloudClass::Track(EOS_HPlayerDataStorageFileTransferRequest request)
{
	if (!request) return(Fail("ERROR STORAGE"));
	if (State == Phase::READING || State == Phase::WRITING) {
		Transfer = request;
	} else {
		EOS_PlayerDataStorageFileTransferRequest_Release(request);
	}
}


bool CloudClass::Matches(EOS_ProductUserId user, char const * filename) const
{
	return(user == Local && filename && ActiveFile == filename);
}


void EOS_CALL CloudClass::Queried(EOS_PlayerDataStorage_QueryFileCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::QUERY || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->LocalUserId != link.Local) return(link.Fail("ERROR STORAGE"));
	// A transfer failure or a bad key must never look like an unused cloud slot.
	if (info->ResultCode == Result::EOS_NotFound) {
		bool const disk = link.DiskMode;
		link.Reset_Transfer_State();
		return(link.Reply(disk ? "MISSING" : "EMPTY"));
	}
	if (info->ResultCode != Result::EOS_Success) return(link.Fail("ERROR STORAGE"));
	link.Read();
}


void CloudClass::Read(void)
{
	EOS_PlayerDataStorage_CopyFileMetadataByFilenameOptions query{EOS_PLAYERDATASTORAGE_COPYFILEMETADATABYFILENAME_API_LATEST, Local, ActiveFile.c_str()};
	EOS_PlayerDataStorage_FileMetadata * meta = nullptr;
	Result const result = EOS_PlayerDataStorage_CopyFileMetadataByFilename(Storage, &query, &meta);
	std::uint32_t const limit = DiskMode ? MAX_FILE_SIZE : MAX_SIZE;
	Expected = result == Result::EOS_Success && meta && Matches(Local, meta->Filename) ? meta->UnencryptedDataSizeBytes : 0;
	if (meta) EOS_PlayerDataStorage_FileMetadata_Release(meta);
	if (!Expected || Expected > limit) return(Fail("ERROR STORAGE"));

	Bytes.clear();
	Bytes.reserve(Expected);
	LastChunk = false;
	State = Phase::READING;
	EOS_PlayerDataStorage_ReadFileOptions options{EOS_PLAYERDATASTORAGE_READFILE_API_LATEST, Local, ActiveFile.c_str(),
		DiskMode ? FILE_CHUNK : MAX_SIZE, Read_Chunk, nullptr};
	Track(EOS_PlayerDataStorage_ReadFile(Storage, &options, this, Read_Done));
}


ReadResult EOS_CALL CloudClass::Read_Chunk(EOS_PlayerDataStorage_ReadFileDataCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::READING || !link.Matches(info->LocalUserId, info->Filename) || link.LastChunk
		|| info->DataChunkLengthBytes > link.Expected - link.Bytes.size() || !info->DataChunk || !info->DataChunkLengthBytes) {
		link.Fail("ERROR STORAGE");
		return(ReadResult::EOS_RR_FailRequest);
	}
	link.Deadline = link.Now + TIMEOUT;
	auto const * data = static_cast<std::uint8_t const *>(info->DataChunk);
	link.Bytes.insert(link.Bytes.end(), data, data + info->DataChunkLengthBytes);
	link.LastChunk = info->bIsLastChunk == EOS_TRUE;
	return(ReadResult::EOS_RR_ContinueReading);
}


void EOS_CALL CloudClass::Read_Done(EOS_PlayerDataStorage_ReadFileCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::READING || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (link.Transfer) EOS_PlayerDataStorageFileTransferRequest_Release(link.Transfer);
	link.Transfer = nullptr;
	if (!link.Matches(info->LocalUserId, info->Filename) || info->ResultCode != Result::EOS_Success || !link.LastChunk
		|| link.Bytes.size() != link.Expected) return(link.Fail("ERROR STORAGE"));
	if (link.DiskMode) {
		bool const wrote = Unpack(link.Bytes) && Write_Local_File(link.LocalPath, link.Bytes);
		link.Reset_Transfer_State();
		if (!wrote) return(link.Fail("ERROR STORAGE"));
		return(link.Reply("DOWNLOADED"));
	}
	std::string text = "PROFILE ";
	text.reserve(8 + link.Bytes.size() * 2);
	for (auto byte : link.Bytes) {
		text.push_back(HEX[byte >> 4]);
		text.push_back(HEX[byte & 15]);
	}
	link.Reset_Transfer_State();
	link.Reply(text);
}


void CloudClass::Save(std::string_view text)
{
	Reset_Transfer_State();
	if (text.empty() || text.size() > 2 * MAX_SIZE || text.size() % 2) return(Fail("ERROR PROTOCOL"));
	for (std::size_t i = 0; i < text.size(); i += 2) {
		auto const high = HEX.find(text[i]);
		auto const low = HEX.find(text[i + 1]);
		if (high == HEX.npos || low == HEX.npos) return(Fail("ERROR PROTOCOL"));
		Bytes.push_back(static_cast<std::uint8_t>(high * 16 + low));
	}
	Offset = 0;
	State = Phase::WRITING;
	EOS_PlayerDataStorage_WriteFileOptions options{EOS_PLAYERDATASTORAGE_WRITEFILE_API_LATEST, Local, ActiveFile.c_str(), MAX_SIZE, Write_Chunk, nullptr};
	Track(EOS_PlayerDataStorage_WriteFile(Storage, &options, this, Saved));
}


void CloudClass::Upload(std::string_view text)
{
	Reset_Transfer_State();
	auto const space = text.find(' ');
	if (space == text.npos) return(Fail("ERROR PROTOCOL"));
	auto const name = text.substr(0, space);
	auto const path_hex = text.substr(space + 1);
	std::wstring path;
	if (!Valid_Cloud_Name(name) || !Decode_Path(path_hex, path)) return(Fail("ERROR PROTOCOL"));
	if (!Read_Local_File(path, Bytes)) return(Fail("ERROR STORAGE"));
	if (name != SAVES_MANIFEST) Pack(Bytes);
	ActiveFile = std::string(name);
	DiskMode = true;
	Offset = 0;
	State = Phase::WRITING;
	EOS_PlayerDataStorage_WriteFileOptions options{EOS_PLAYERDATASTORAGE_WRITEFILE_API_LATEST, Local, ActiveFile.c_str(), FILE_CHUNK, Write_Chunk, nullptr};
	Track(EOS_PlayerDataStorage_WriteFile(Storage, &options, this, Saved));
}


void CloudClass::Download(std::string_view text)
{
	Reset_Transfer_State();
	auto const space = text.find(' ');
	if (space == text.npos) return(Fail("ERROR PROTOCOL"));
	auto const name = text.substr(0, space);
	auto const path_hex = text.substr(space + 1);
	std::wstring path;
	if (!Valid_Cloud_Name(name) || !Decode_Path(path_hex, path)) return(Fail("ERROR PROTOCOL"));
	ActiveFile = std::string(name);
	LocalPath = std::move(path);
	DiskMode = true;
	State = Phase::QUERY;
	EOS_PlayerDataStorage_QueryFileOptions options{EOS_PLAYERDATASTORAGE_QUERYFILE_API_LATEST, Local, ActiveFile.c_str()};
	EOS_PlayerDataStorage_QueryFile(Storage, &options, this, Queried);
}


void CloudClass::Erase(std::string_view name)
{
	Reset_Transfer_State();
	if (!Valid_Cloud_Name(name) || name == SAVES_MANIFEST) return(Fail("ERROR PROTOCOL"));
	ActiveFile = std::string(name);
	State = Phase::DELETING;
	EOS_PlayerDataStorage_DeleteFileOptions options{EOS_PLAYERDATASTORAGE_DELETEFILE_API_LATEST, Local, ActiveFile.c_str()};
	EOS_PlayerDataStorage_DeleteFile(Storage, &options, this, Deleted);
}


void EOS_CALL CloudClass::Deleted(EOS_PlayerDataStorage_DeleteFileCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::DELETING || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->LocalUserId != link.Local) return(link.Fail("ERROR STORAGE"));
	link.Reset_Transfer_State();
	// A client policy may withhold deletion, which must not end an otherwise good backup.
	bool const gone = info->ResultCode == Result::EOS_Success || info->ResultCode == Result::EOS_NotFound;
	link.Reply(gone ? "DELETED" : "KEPT");
}


WriteResult EOS_CALL CloudClass::Write_Chunk(EOS_PlayerDataStorage_WriteFileDataCallbackInfo const * info, void * buffer, std::uint32_t * count)
{
	auto & link = Owner(info);
	*count = 0;
	if (link.State != Phase::WRITING || !link.Matches(info->LocalUserId, info->Filename) || !buffer
		|| !info->DataBufferLengthBytes || link.Offset >= link.Bytes.size()) {
		link.Fail("ERROR STORAGE");
		return(WriteResult::EOS_WR_FailRequest);
	}
	link.Deadline = link.Now + TIMEOUT;
	*count = static_cast<std::uint32_t>(std::min<std::size_t>(info->DataBufferLengthBytes, link.Bytes.size() - link.Offset));
	std::memcpy(buffer, link.Bytes.data() + link.Offset, *count);
	link.Offset += *count;
	return(link.Offset == link.Bytes.size() ? WriteResult::EOS_WR_CompleteRequest : WriteResult::EOS_WR_ContinueWriting);
}


void EOS_CALL CloudClass::Saved(EOS_PlayerDataStorage_WriteFileCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::WRITING || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (link.Transfer) EOS_PlayerDataStorageFileTransferRequest_Release(link.Transfer);
	link.Transfer = nullptr;
	if (!link.Matches(info->LocalUserId, info->Filename) || info->ResultCode != Result::EOS_Success
		|| link.Offset != link.Bytes.size()) return(link.Fail("ERROR STORAGE"));
	std::string const reply = link.DiskMode ? "UPLOADED " + std::to_string(link.Bytes.size()) : "SAVED";
	link.Reset_Transfer_State();
	link.Reply(reply);
}


void CloudClass::Unlock(std::string_view text)
{
	std::array<std::string, 16> ids;
	std::array<char const *, 16> names{};
	std::uint32_t count = 0;
	bool const valid = Each_Field(text, [&](std::string_view id) {
		if (count >= ids.size() || !id.starts_with("ACH_") || id.size() < 5 || id.size() > 64
			|| id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != id.npos) return(false);
		for (std::uint32_t i = 0; i < count; ++i) {
			if (ids[i] == id) return(false);
		}
		ids[count] = id;
		names[count] = ids[count].c_str();
		++count;
		return(true);
	});
	if (!valid) return(Fail("ERROR PROTOCOL"));
	State = Phase::UNLOCKING;
	EOS_Achievements_UnlockAchievementsOptions options{EOS_ACHIEVEMENTS_UNLOCKACHIEVEMENTS_API_LATEST, Local, names.data(), count};
	EOS_Achievements_UnlockAchievements(Achievements, &options, this, Unlocked);
}


void EOS_CALL CloudClass::Unlocked(EOS_Achievements_OnUnlockAchievementsCompleteCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::UNLOCKING || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	// A repeated batch can succeed with zero newly unlocked achievements.
	if (info->UserId != link.Local || (info->ResultCode != Result::EOS_Success && info->ResultCode != Result::EOS_NoChange)) {
		return(link.Fail("ERROR UNLOCK"));
	}
	link.Reply("UNLOCKED");
}


void CloudClass::Ingest(std::string_view text)
{
	constexpr std::array names{"OPENTS_PLAYED", "OPENTS_WINS", "OPENTS_KILLS", "OPENTS_GDI_WINS", "OPENTS_NOD_WINS"};
	std::array<EOS_Stats_IngestData, names.size()> data{};
	std::uint32_t count = 0;
	bool const valid = Each_Field(text, [&](std::string_view field) {
		if (count >= names.size() || field.size() > 10 || field.front() < '0' || field.front() > '9') return(false);
		std::int32_t value = 0;
		auto const end = field.data() + field.size();
		auto const result = std::from_chars(field.data(), end, value);
		if (result.ec != std::errc{} || result.ptr != end) return(false);
		data[count] = {EOS_STATS_INGESTDATA_API_LATEST, names[count], value};
		++count;
		return(true);
	});
	if (!valid || count != names.size()) return(Fail("ERROR PROTOCOL"));
	State = Phase::INGESTING;
	EOS_Stats_IngestStatOptions options{EOS_STATS_INGESTSTAT_API_LATEST, Local, data.data(), count, Local};
	EOS_Stats_IngestStat(Stats, &options, this, Ingested);
}


void EOS_CALL CloudClass::Ingested(EOS_Stats_IngestStatCompleteCallbackInfo const * info)
{
	auto & link = Owner(info);
	if (link.State != Phase::INGESTING || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->LocalUserId != link.Local || info->TargetUserId != link.Local || info->ResultCode != Result::EOS_Success) {
		return(link.Fail("ERROR STATS"));
	}
	link.Reply("STORED");
}
