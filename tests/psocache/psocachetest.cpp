#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "psocache.h"
#include "recordpack.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); ++_Failures; } } while (0)

static std::string Make_Temp_Root(char const * tag)
{
	char temp_dir[MAX_PATH] = {};
	DWORD const len = GetTempPathA(sizeof(temp_dir), temp_dir);
	if (len == 0 || len >= sizeof(temp_dir)) {
		return(".");
	}
	std::string path = std::string(temp_dir) + "opents_psocache_test_" + tag + "_" + std::to_string(GetCurrentProcessId());
	std::error_code ec;
	fs::remove_all(path, ec);
	return(path);
}

static std::vector<uint8_t> Make_Blob(size_t size, uint8_t seed)
{
	std::vector<uint8_t> data(size);
	for (size_t i = 0; i < size; ++i) {
		data[i] = static_cast<uint8_t>((i * 37u + seed * 13u) & 0xFFu);
	}
	return(data);
}

static void Test_Lazy_Dir_And_Round_Trip(void)
{
	std::string const root = Make_Temp_Root("roundtrip");
	{
		PsoDiskCache cache;
		CHECK(cache.Initialize(root, "Direct3D 12_10de_2684_26.12.10"));
		CHECK(cache.Is_Initialized());
		CHECK(!fs::exists(cache.Cache_Directory()));
		CHECK(cache.Read_Size(0x1234ull) == 0);

		std::vector<uint8_t> const blob = Make_Blob(256, 7);
		cache.Write(0x1234ull, blob.data(), static_cast<uint32_t>(blob.size()));
		CHECK(fs::exists(cache.Cache_Directory()));
		CHECK(cache.Entry_Count() == 1);
		CHECK(cache.Total_Bytes() == 256);
		CHECK(cache.Write_Count() == 1);

		// Writing identical content should not re-write disk.
		cache.Write(0x1234ull, blob.data(), static_cast<uint32_t>(blob.size()));
		CHECK(cache.Write_Count() == 1);

		cache.Shutdown();
	}

	{
		PsoDiskCache cache;
		CHECK(cache.Initialize(root, "Direct3D 12_10de_2684_26.12.10"));
		CHECK(cache.Entry_Count() == 1);
		uint32_t const sz = cache.Read_Size(0x1234ull);
		CHECK(sz == 256);
		std::vector<uint8_t> out(sz, 0);
		CHECK(cache.Read(0x1234ull, out.data(), sz));
		CHECK(out == Make_Blob(256, 7));
		CHECK(cache.Hit_Count() == 1);
		cache.Shutdown();
	}

	std::error_code ec;
	fs::remove_all(root, ec);
}

static void Test_Scope_Isolation(void)
{
	std::string const root = Make_Temp_Root("scope");
	PsoDiskCache cache_a;
	PsoDiskCache cache_b;
	CHECK(cache_a.Initialize(root, "Direct3D_12_10de_2684_26.12.10"));
	CHECK(cache_b.Initialize(root, "Vulkan_10de_2684_26.12.10"));

	std::vector<uint8_t> const blob_a = Make_Blob(128, 1);
	std::vector<uint8_t> const blob_b = Make_Blob(192, 2);
	cache_a.Write(0x42ull, blob_a.data(), static_cast<uint32_t>(blob_a.size()));
	cache_b.Write(0x42ull, blob_b.data(), static_cast<uint32_t>(blob_b.size()));

	CHECK(cache_a.Read_Size(0x42ull) == 128);
	CHECK(cache_b.Read_Size(0x42ull) == 192);

	std::vector<uint8_t> out_a(128);
	std::vector<uint8_t> out_b(192);
	CHECK(cache_a.Read(0x42ull, out_a.data(), 128));
	CHECK(cache_b.Read(0x42ull, out_b.data(), 192));
	CHECK(out_a == blob_a);
	CHECK(out_b == blob_b);

	cache_a.Shutdown();
	cache_b.Shutdown();
	std::error_code ec;
	fs::remove_all(root, ec);
}

static void Test_Corruption_Resilience(void)
{
	std::string const root = Make_Temp_Root("corrupt");
	std::string dir;
	{
		PsoDiskCache cache;
		CHECK(cache.Initialize(root, "d3d12_test"));
		dir = cache.Cache_Directory();
		std::vector<uint8_t> const blob1 = Make_Blob(128, 3);
		std::vector<uint8_t> const blob2 = Make_Blob(128, 4);
		cache.Write(0x1111ull, blob1.data(), static_cast<uint32_t>(blob1.size()));
		cache.Write(0x2222ull, blob2.data(), static_cast<uint32_t>(blob2.size()));
		cache.Shutdown();
	}

	// Corrupt last byte of 0x1111's payload.
	std::string const path1 = dir + "\\0000000000001111.bin";
	{
		std::fstream f(path1, std::ios::in | std::ios::out | std::ios::binary);
		CHECK(f.is_open());
		f.seekg(-1, std::ios::end);
		char ch = 0;
		f.get(ch);
		ch ^= 0x55;
		f.seekp(-1, std::ios::end);
		f.put(ch);
	}

	// Truncate 0x2222 and leave an orphaned .tmp file.
	std::string const path2 = dir + "\\0000000000002222.bin";
	fs::resize_file(path2, 16);
	std::string const tmp_path = dir + "\\0000000000003333.bin.tmp";
	{
		std::ofstream tmp(tmp_path, std::ios::binary);
		tmp << "partial";
	}

	{
		PsoDiskCache cache;
		CHECK(cache.Initialize(root, "d3d12_test"));
		// Truncated file and .tmp file should be purged on scan.
		CHECK(!fs::exists(path2));
		CHECK(!fs::exists(tmp_path));
		CHECK(cache.Read_Size(0x2222ull) == 0);

		// Bit-flipped payload passes header scan, fails checksum on Read, and gets purged.
		uint32_t const sz = cache.Read_Size(0x1111ull);
		CHECK(sz == 128);
		std::vector<uint8_t> out(sz, 0);
		CHECK(!cache.Read(0x1111ull, out.data(), sz));
		CHECK(!fs::exists(path1));
		CHECK(cache.Entry_Count() == 0);
		CHECK(cache.Read_Size(0x1111ull) == 0);
		cache.Shutdown();
	}

	std::error_code ec;
	fs::remove_all(root, ec);
}

static void Test_Eviction_Caps(void)
{
	std::string const root = Make_Temp_Root("evict");
	PsoDiskCache cache;
	// Cap at 3 entries or 256 bytes.
	CHECK(cache.Initialize(root, "evict_scope", 3u, 256u));

	std::vector<uint8_t> const b1 = Make_Blob(64, 1);
	std::vector<uint8_t> const b2 = Make_Blob(64, 2);
	std::vector<uint8_t> const b3 = Make_Blob(64, 3);
	std::vector<uint8_t> const b4 = Make_Blob(64, 4);

	cache.Write(1ull, b1.data(), 64);
	cache.Write(2ull, b2.data(), 64);
	cache.Write(3ull, b3.data(), 64);
	// Touch key 1 so key 2 becomes LRU.
	CHECK(cache.Read_Size(1ull) == 64);
	cache.Write(4ull, b4.data(), 64);

	CHECK(cache.Entry_Count() == 3);
	CHECK(cache.Read_Size(1ull) == 64);
	CHECK(cache.Read_Size(2ull) == 0);
	CHECK(cache.Read_Size(3ull) == 64);
	CHECK(cache.Read_Size(4ull) == 64);

	// Now write a 160-byte blob; total bytes must stay <= 256 (evicts 3 and 4 or oldest).
	std::vector<uint8_t> const b5 = Make_Blob(160, 5);
	cache.Write(5ull, b5.data(), 160);
	CHECK(cache.Total_Bytes() <= 256);
	CHECK(cache.Read_Size(5ull) == 160);

	cache.Shutdown();
	std::error_code ec;
	fs::remove_all(root, ec);
}

static void Test_Concurrency(void)
{
	std::string const root = Make_Temp_Root("threads");
	PsoDiskCache cache;
	CHECK(cache.Initialize(root, "thread_scope"));

	std::vector<std::thread> workers;
	for (int t = 0; t < 4; ++t) {
		workers.emplace_back([&cache, t]() {
			for (int i = 0; i < 40; ++i) {
				uint64_t const key = static_cast<uint64_t>(t * 100 + (i % 10));
				std::vector<uint8_t> const blob = Make_Blob(96, static_cast<uint8_t>(t + i));
				cache.Write(key, blob.data(), static_cast<uint32_t>(blob.size()));
				uint32_t const sz = cache.Read_Size(key);
				if (sz > 0) {
					std::vector<uint8_t> out(sz);
					cache.Read(key, out.data(), sz);
				}
			}
		});
	}
	for (std::thread & w : workers) {
		w.join();
	}

	CHECK(cache.Entry_Count() <= 40);
	cache.Shutdown();
	std::error_code ec;
	fs::remove_all(root, ec);
}

static void Test_Scope_Sanitization(void)
{
	CHECK(PsoDiskCache::Sanitize_Scope_Key("") == "default");
	CHECK(PsoDiskCache::Sanitize_Scope_Key(".") == "default");
	CHECK(PsoDiskCache::Sanitize_Scope_Key("..") == "default");
	CHECK(PsoDiskCache::Sanitize_Scope_Key("...") == "default");
	CHECK(PsoDiskCache::Sanitize_Scope_Key("scope...") == "scope");
	CHECK(PsoDiskCache::Sanitize_Scope_Key("../escape") == ".._escape");

	// Initializing with ".." must never touch files in the parent root directory.
	std::string const root = Make_Temp_Root("dotdot");
	std::error_code ec;
	fs::create_directories(root, ec);
	std::string const sentinel_bin = root + "\\keep.bin";
	std::string const sentinel_tmp = root + "\\keep.tmp";
	{
		std::ofstream f1(sentinel_bin, std::ios::binary);
		f1 << "keep";
		std::ofstream f2(sentinel_tmp, std::ios::binary);
		f2 << "keep";
	}
	{
		PsoDiskCache cache;
		CHECK(cache.Initialize(root, ".."));
		CHECK(cache.Cache_Directory() == root + "\\default");
		CHECK(fs::exists(sentinel_bin));
		CHECK(fs::exists(sentinel_tmp));
		cache.Shutdown();
	}
	fs::remove_all(root, ec);
}

// Each build has its own scope folder; opening the cache deletes older builds' folders, keeping the
// most recently written other one, and never deletes a file the cache did not write.
static void Test_Old_Scopes_Pruned(void)
{
	std::string const root = Make_Temp_Root("prune");
	std::error_code ec;
	char const * const scopes[3] = {"D3D12_x64_10de_2684_26.12.10_aaaa", "D3D12_x64_10de_2684_26.12.11_bbbb", "Vulkan_x64_10de_2684_26.12.12_cccc"};
	auto const scope_dir = [&](int i) { return(root + "\\" + PsoDiskCache::Sanitize_Scope_Key(scopes[i])); };
	{
		// The newest build's folder through the cache itself (nothing else exists yet, so nothing is pruned).
		PsoDiskCache cache;
		CHECK(cache.Initialize(root, scopes[2]));
		std::vector<uint8_t> const blob = Make_Blob(96, 2);
		cache.Write(0x12ull, blob.data(), static_cast<uint32_t>(blob.size()));
		cache.Shutdown();
	}
	for (int i = 0; i < 2; ++i) {
		fs::create_directories(scope_dir(i), ec);
		std::ofstream f(scope_dir(i) + "\\000000000000001" + std::to_string(i) + ".bin", std::ios::binary);
		f << "blob";
	}
	auto const age = [&](int i, int hours) {
		// std::filesystem cannot set a folder's time on Windows; the cache ranks folders by it.
		HANDLE dir = CreateFileA(scope_dir(i).c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
		CHECK(dir != INVALID_HANDLE_VALUE);
		FILETIME now = {};
		GetSystemTimeAsFileTime(&now);
		ULARGE_INTEGER t;
		t.LowPart = now.dwLowDateTime;
		t.HighPart = now.dwHighDateTime;
		t.QuadPart -= static_cast<unsigned long long>(hours) * 36000000000ull;
		FILETIME when = {t.LowPart, t.HighPart};
		CHECK(SetFileTime(dir, nullptr, nullptr, &when) != FALSE);
		CloseHandle(dir);
	};
	age(1, 20);
	age(2, 10);
	std::string const foreign = scope_dir(0) + "\\notes.txt";
	{
		std::ofstream f(foreign, std::ios::binary);
		f << "not a cache file";
	}
	age(0, 30);

	std::string const stray = root + "\\stray.bin";
	{
		std::ofstream f(stray, std::ios::binary);
		f << "keep";
	}

	PsoDiskCache cache;
	CHECK(cache.Initialize(root, "D3D12_x64_10de_2684_26.12.13_dddd"));
	CHECK(fs::exists(scope_dir(2)));
	CHECK(fs::exists(scope_dir(2) + "\\0000000000000012.bin"));
	CHECK(!fs::exists(scope_dir(1)));
	CHECK(fs::exists(foreign));
	CHECK(!fs::exists(scope_dir(0) + "\\0000000000000010.bin"));
	CHECK(fs::exists(scope_dir(0)));
	CHECK(fs::exists(stray));

	PsoDiskCache again;
	CHECK(again.Initialize(root, scopes[2]));
	CHECK(again.Read_Size(0x12ull) == 96);
	again.Shutdown();
	cache.Shutdown();
	fs::remove_all(root, ec);
}

// The pipelines a new installation starts with come out as they went in, and nothing comes out of damaged ones.
void Test_Record_Pack(void)
{
	struct Record { uint32_t A[80]; uint8_t B[7]; };
	std::vector<Record> records(5);
	for (size_t i = 0; i < records.size(); i++) {
		std::memset(&records[i], 0, sizeof(Record));
		records[i].A[3] = (uint32_t)i * 77u;
		records[i].A[79] = 0xFFFFFFFFu - (uint32_t)i;
		records[i].B[i] = 9;
	}
	std::memset(&records[4], 0xA5, sizeof(Record));

	std::vector<uint8_t> const packed = RecordPack::Pack(7u, records);
	std::vector<Record> const back = RecordPack::Unpack<Record>(7u, packed.data(), packed.size(), 100u);
	CHECK(back.size() == records.size() && std::memcmp(back.data(), records.data(), records.size() * sizeof(Record)) == 0);
	CHECK(packed.size() < records.size() * sizeof(Record));
	CHECK(RecordPack::Unpack<Record>(8u, packed.data(), packed.size(), 100u).empty());
	CHECK(RecordPack::Unpack<Record>(7u, packed.data(), packed.size(), 4u).empty());
	CHECK(RecordPack::Unpack<uint32_t>(7u, packed.data(), packed.size(), 100u).empty());
	CHECK(RecordPack::Unpack<Record>(7u, packed.data(), packed.size(), 100u).size() == 5);

	int taken = 0;
	for (size_t i = 0; i < packed.size(); i++) {
		std::vector<uint8_t> bad(packed);
		bad[i] ^= 0x10;
		taken += RecordPack::Unpack<Record>(7u, bad.data(), bad.size(), 100u).empty() ? 0 : 1;
		taken += RecordPack::Unpack<Record>(7u, packed.data(), i, 100u).empty() ? 0 : 1;
	}
	CHECK(taken == 0);

	// A right checksum over wrong counts.
	std::vector<uint8_t> forged(packed);
	forged[sizeof(RecordPack::Head)] = 0;
	forged[sizeof(RecordPack::Head) + 1] = 0;
	RecordPack::Head head;
	std::memcpy(&head, forged.data(), sizeof(head));
	head.Sum = RecordPack::Checksum(forged.data() + sizeof(head), forged.size() - sizeof(head));
	std::memcpy(forged.data(), &head, sizeof(head));
	CHECK(RecordPack::Unpack<Record>(7u, forged.data(), forged.size(), 100u).empty());
}

int main(void)
{
	Test_Record_Pack();
	Test_Lazy_Dir_And_Round_Trip();
	Test_Old_Scopes_Pruned();
	Test_Scope_Isolation();
	Test_Scope_Sanitization();
	Test_Corruption_Resilience();
	Test_Eviction_Caps();
	Test_Concurrency();

	if (_Failures == 0) {
		std::printf("PsoCacheTest: all checks passed\n");
	}
	return(_Failures == 0 ? 0 : 1);
}
