// Optional per-user storage, achievement and statistics helper.

#pragma once

#include "account.h"

#include <eos_achievements.h>
#include <eos_playerdatastorage.h>
#include <eos_stats.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>


class CloudClass final : public AccountLoginClass
{
	public:
		using WriteType = bool (*)(std::string_view);

		CloudClass(EOS_HConnect connect, EOS_HPlayerDataStorage storage, EOS_HAchievements achievements, EOS_HStats stats, WriteType write,
			EOS_HAuth auth = nullptr, AskType ask = AskType::NEVER, char const * record = nullptr);
		~CloudClass(void);
		void Start(std::uint64_t now);
		void Tick(std::uint64_t now);
		void Feed(std::string_view bytes);
		bool Running(void) const override {return(State != Phase::STOPPED && State != Phase::FAILED);}
		bool Failed(void) const {return(State == Phase::FAILED);}

	private:
		enum class Phase {LOGIN, READY, QUERY, READING, WRITING, DELETING, UNLOCKING, INGESTING, FORGETTING, STOPPED, FAILED};

		void Asking(void) override;
		void Signed_In(std::string const & name, bool account) override;
		void Forgotten(void) override {if (State == Phase::FORGETTING) Reply("FORGOTTEN");}
		void Refused(std::string const & error) override {Fail(error);}
		void Fail(std::string_view message);
		void Reply(std::string_view message);
		void Command(std::string_view line);
		void Read(void);
		void Save(std::string_view text);
		void Upload(std::string_view text);
		void Download(std::string_view text);
		void Erase(std::string_view name);
		void Unlock(std::string_view text);
		void Ingest(std::string_view text);
		void Track(EOS_HPlayerDataStorageFileTransferRequest request);
		bool Matches(EOS_ProductUserId user, char const * filename) const;
		void Reset_Transfer_State(void);

		static void EOS_CALL Queried(EOS_PlayerDataStorage_QueryFileCallbackInfo const * info);
		static EOS_PlayerDataStorage_EReadResult EOS_CALL Read_Chunk(EOS_PlayerDataStorage_ReadFileDataCallbackInfo const * info);
		static void EOS_CALL Read_Done(EOS_PlayerDataStorage_ReadFileCallbackInfo const * info);
		static EOS_PlayerDataStorage_EWriteResult EOS_CALL Write_Chunk(EOS_PlayerDataStorage_WriteFileDataCallbackInfo const * info,
			void * buffer, std::uint32_t * count);
		static void EOS_CALL Saved(EOS_PlayerDataStorage_WriteFileCallbackInfo const * info);
		static void EOS_CALL Deleted(EOS_PlayerDataStorage_DeleteFileCallbackInfo const * info);
		static void EOS_CALL Unlocked(EOS_Achievements_OnUnlockAchievementsCompleteCallbackInfo const * info);
		static void EOS_CALL Ingested(EOS_Stats_IngestStatCompleteCallbackInfo const * info);

		EOS_HPlayerDataStorage const Storage;
		EOS_HAchievements const Achievements;
		EOS_HStats const Stats;
		WriteType const Write;
		std::string const Record;	// The file READ and WRITE work on.
		Phase State = Phase::LOGIN;
		std::uint64_t Now = 0;
		std::uint64_t Deadline = 0;
		std::string Input;
		EOS_HPlayerDataStorageFileTransferRequest Transfer = nullptr;
		std::vector<std::uint8_t> Bytes;
		std::string ActiveFile;
		std::wstring LocalPath;
		bool DiskMode = false;
		std::uint32_t Expected = 0;
		bool LastChunk = false;
		std::size_t Offset = 0;
};
