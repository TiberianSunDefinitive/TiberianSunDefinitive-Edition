#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace EvaRegistry {

inline std::string_view Trim_Ascii(std::string_view text)
{
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
		text.remove_prefix(1);
	}
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
		text.remove_suffix(1);
	}
	return(text);
}

inline bool Equals_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return(false);
		}
	}
	return(true);
}

enum class ControlMode : uint8_t {
	Standard = 0,
	Queue = 1,
	Interrupt = 2,
	QueuedInterrupt = 3,
};

enum class PriorityLevel : uint8_t {
	Low = 0,
	Normal = 1,
	Important = 2,
	Critical = 3,
};

enum class SubtitleCategory : uint8_t {
	Scenario = 0,
	System = 1,
};

enum class SubtitleMode : uint8_t {
	None = 0,
	All = 1,
	Scenario = 2,
	System = 3,
};

inline ControlMode Parse_Control(char const * raw, ControlMode fallback)
{
	if (raw == nullptr) {
		return(fallback);
	}
	std::string_view const text = Trim_Ascii(raw);
	if (Equals_Ignore_Case(text, "STANDARD")) return(ControlMode::Standard);
	if (Equals_Ignore_Case(text, "QUEUE")) return(ControlMode::Queue);
	if (Equals_Ignore_Case(text, "INTERRUPT")) return(ControlMode::Interrupt);
	if (Equals_Ignore_Case(text, "QUEUED_INTERRUPT")) return(ControlMode::QueuedInterrupt);
	return(fallback);
}

inline PriorityLevel Parse_Priority(char const * raw, PriorityLevel fallback)
{
	if (raw == nullptr) {
		return(fallback);
	}
	std::string_view const text = Trim_Ascii(raw);
	if (Equals_Ignore_Case(text, "LOW")) return(PriorityLevel::Low);
	if (Equals_Ignore_Case(text, "NORMAL")) return(PriorityLevel::Normal);
	if (Equals_Ignore_Case(text, "IMPORTANT")) return(PriorityLevel::Important);
	if (Equals_Ignore_Case(text, "CRITICAL")) return(PriorityLevel::Critical);
	return(fallback);
}

inline SubtitleCategory Parse_Category(char const * raw, SubtitleCategory fallback)
{
	if (raw == nullptr) {
		return(fallback);
	}
	std::string_view const text = Trim_Ascii(raw);
	if (Equals_Ignore_Case(text, "System")) return(SubtitleCategory::System);
	if (Equals_Ignore_Case(text, "Scenario")) return(SubtitleCategory::Scenario);
	return(fallback);
}

inline SubtitleMode Parse_Subtitle_Mode(char const * raw)
{
	if (raw == nullptr) {
		return(SubtitleMode::None);
	}
	std::string_view const text = Trim_Ascii(raw);
	if (Equals_Ignore_Case(text, "All")) return(SubtitleMode::All);
	if (Equals_Ignore_Case(text, "Scenario")) return(SubtitleMode::Scenario);
	if (Equals_Ignore_Case(text, "System")) return(SubtitleMode::System);
	return(SubtitleMode::None);
}

inline char const * Format_Subtitle_Mode(SubtitleMode mode)
{
	switch (mode) {
		case SubtitleMode::All: return("All");
		case SubtitleMode::Scenario: return("Scenario");
		case SubtitleMode::System: return("System");
		case SubtitleMode::None:
		default:
			return("None");
	}
}

inline constexpr bool Should_Show_Subtitle(SubtitleMode mode, SubtitleCategory category, bool has_text)
{
	if (!has_text || mode == SubtitleMode::None) {
		return(false);
	}
	if (mode == SubtitleMode::All) {
		return(true);
	}
	if (mode == SubtitleMode::Scenario) {
		return(category == SubtitleCategory::Scenario);
	}
	return(category == SubtitleCategory::System);
}

inline float Sanitize_Delay(double seconds, float fallback)
{
	if (!std::isfinite(seconds) || seconds < 0.0) {
		return(fallback);
	}
	return(static_cast<float>(std::clamp(seconds, 0.0, 30.0)));
}

inline float Sanitize_Volume(double vol, float fallback)
{
	if (!std::isfinite(vol) || vol < 0.0) {
		return(fallback);
	}
	return(static_cast<float>(std::clamp(vol, 0.0, 4.0)));
}

inline float Sanitize_FShift(double shift, float fallback)
{
	if (!std::isfinite(shift) || shift <= 0.0) {
		return(fallback);
	}
	return(static_cast<float>(std::clamp(shift, 0.25, 4.0)));
}

inline int Pitch_Permille(float fshift)
{
	if (!std::isfinite(fshift) || fshift <= 0.0f) {
		return(1000);
	}
	return(std::clamp(static_cast<int>(std::llround(static_cast<double>(fshift) * 1000.0)), 250, 4000));
}

inline int Effective_Volume(int base_volume, float mult)
{
	if (!std::isfinite(mult) || mult <= 0.0f || base_volume <= 0) {
		return(0);
	}
	return(std::clamp(static_cast<int>(std::llround(static_cast<double>(base_volume) * static_cast<double>(mult))), 0, 255));
}

inline int Delay_Ticks(float delay_seconds, int ticks_per_second)
{
	if (!std::isfinite(delay_seconds) || delay_seconds <= 0.0f || ticks_per_second <= 0) {
		return(0);
	}
	return(std::max(0, static_cast<int>(std::llround(static_cast<double>(delay_seconds) * static_cast<double>(ticks_per_second)))));
}

struct Defaults {
	PriorityLevel Priority = PriorityLevel::Normal;
	float DelaySeconds = 0.2f;
	float Volume = 1.0f;
	float FShift = 1.0f;
};

struct Announcement {
	std::string Name;
	std::string Sound;
	std::string Text;
	SubtitleCategory Category = SubtitleCategory::Scenario;
	PriorityLevel Priority = PriorityLevel::Normal;
	ControlMode Control = ControlMode::Standard;
	float DelaySeconds = 0.2f;
	float Volume = 1.0f;
	float FShift = 1.0f;
	std::vector<std::pair<std::string, std::string>> SideSounds;
};

struct Registry {
	bool IsCustom = false;
	Defaults DefaultSettings{};
	std::vector<Announcement> Entries;

	void Reset(void)
	{
		IsCustom = false;
		DefaultSettings = Defaults{};
		Entries.clear();
	}

	int Add_Entry(Announcement entry)
	{
		std::string_view const name = Trim_Ascii(entry.Name);
		if (name.empty()) {
			return(-1);
		}
		for (Announcement const & existing : Entries) {
			if (Equals_Ignore_Case(existing.Name, name)) {
				return(-1);
			}
		}
		entry.Name.assign(name);
		if (entry.Sound.empty()) {
			entry.Sound = entry.Name;
		}
		Entries.push_back(std::move(entry));
		return(static_cast<int>(Entries.size() - 1));
	}

	int Find_By_Name(char const * name) const
	{
		if (name == nullptr) {
			return(-1);
		}
		std::string_view const trimmed = Trim_Ascii(name);
		if (trimmed.empty() || Equals_Ignore_Case(trimmed, "none") || Equals_Ignore_Case(trimmed, "<none>")) {
			return(-1);
		}
		for (size_t i = 0; i < Entries.size(); ++i) {
			if (Equals_Ignore_Case(Entries[i].Name, trimmed)) {
				return(static_cast<int>(i));
			}
		}
		return(-1);
	}

	int Translate_Legacy_Id(int legacy_id, char const * const * legacy_table, int legacy_count) const
	{
		if (legacy_id < 0 || legacy_id >= legacy_count) {
			return(-1);
		}
		if (!IsCustom) {
			return(legacy_id);
		}
		if (legacy_table == nullptr || legacy_table[legacy_id] == nullptr) {
			return(-1);
		}
		return(Find_By_Name(legacy_table[legacy_id]));
	}

	std::string Resolve_Sound_Stem(int id, char const * side_name) const
	{
		if (id < 0 || id >= static_cast<int>(Entries.size())) {
			return(std::string());
		}
		Announcement const & entry = Entries[static_cast<size_t>(id)];
		if (side_name != nullptr && side_name[0] != '\0') {
			for (auto const & pair : entry.SideSounds) {
				if (Equals_Ignore_Case(pair.first, side_name) && !pair.second.empty()) {
					return(pair.second);
				}
			}
		}
		if (!entry.Sound.empty()) {
			return(entry.Sound);
		}
		return(entry.Name);
	}

	bool Validate_Required_Name(char const * name) const
	{
		return(Find_By_Name(name) >= 0);
	}
};

struct PriorityQueue {
	static constexpr int MAX_QUEUE = 16;

	enum class SubmitResult : uint8_t {
		DroppedDuplicate,
		DroppedLowerPriority,
		Queued,
		InterruptNow,
	};

	int StandardSlot = -1;
	PriorityLevel StandardPriority = PriorityLevel::Low;
	std::vector<std::pair<int, PriorityLevel>> InterruptQueue;
	std::vector<std::pair<int, PriorityLevel>> NormalQueue;

	void Clear(void)
	{
		StandardSlot = -1;
		StandardPriority = PriorityLevel::Low;
		InterruptQueue.clear();
		NormalQueue.clear();
	}

	bool Empty(void) const
	{
		return(StandardSlot < 0 && InterruptQueue.empty() && NormalQueue.empty());
	}

	bool Contains(int id) const
	{
		if (StandardSlot == id) {
			return(true);
		}
		for (auto const & item : InterruptQueue) {
			if (item.first == id) return(true);
		}
		for (auto const & item : NormalQueue) {
			if (item.first == id) return(true);
		}
		return(false);
	}

	static SubmitResult Insert_Prioritized(std::vector<std::pair<int, PriorityLevel>> & queue, int id, PriorityLevel priority)
	{
		if (static_cast<int>(queue.size()) >= MAX_QUEUE) {
			size_t lowest_idx = 0;
			for (size_t i = 1; i < queue.size(); ++i) {
				if (static_cast<int>(queue[i].second) <= static_cast<int>(queue[lowest_idx].second)) {
					lowest_idx = i;
				}
			}
			if (static_cast<int>(priority) <= static_cast<int>(queue[lowest_idx].second)) {
				return(SubmitResult::DroppedLowerPriority);
			}
			queue.erase(queue.begin() + static_cast<ptrdiff_t>(lowest_idx));
		}
		size_t pos = queue.size();
		for (size_t i = 0; i < queue.size(); ++i) {
			if (static_cast<int>(priority) > static_cast<int>(queue[i].second)) {
				pos = i;
				break;
			}
		}
		queue.insert(queue.begin() + static_cast<ptrdiff_t>(pos), std::make_pair(id, priority));
		return(SubmitResult::Queued);
	}

	SubmitResult Submit(int id, ControlMode control, PriorityLevel priority, bool urgent_now, int current_playing)
	{
		if (id < 0 || id == current_playing || Contains(id)) {
			return(SubmitResult::DroppedDuplicate);
		}
		ControlMode const effective = (urgent_now && control != ControlMode::Interrupt)
			? ControlMode::QueuedInterrupt
			: control;

		if (effective == ControlMode::Interrupt) {
			Clear();
			InterruptQueue.push_back(std::make_pair(id, priority));
			return(SubmitResult::InterruptNow);
		}
		if (effective == ControlMode::QueuedInterrupt) {
			StandardSlot = -1;
			StandardPriority = PriorityLevel::Low;
			return(Insert_Prioritized(InterruptQueue, id, priority));
		}
		if (effective == ControlMode::Standard) {
			if (!InterruptQueue.empty()) {
				return(SubmitResult::DroppedLowerPriority);
			}
			for (auto const & item : NormalQueue) {
				if (item.second == PriorityLevel::Critical) {
					return(SubmitResult::DroppedLowerPriority);
				}
			}
			if (StandardSlot >= 0 && static_cast<int>(priority) <= static_cast<int>(StandardPriority)) {
				return(SubmitResult::DroppedLowerPriority);
			}
			StandardSlot = id;
			StandardPriority = priority;
			return(SubmitResult::Queued);
		}
		return(Insert_Prioritized(NormalQueue, id, priority));
	}

	int Pop_Next(void)
	{
		if (!InterruptQueue.empty()) {
			int const id = InterruptQueue.front().first;
			InterruptQueue.erase(InterruptQueue.begin());
			return(id);
		}
		if (StandardSlot >= 0) {
			int const id = StandardSlot;
			StandardSlot = -1;
			StandardPriority = PriorityLevel::Low;
			return(id);
		}
		if (!NormalQueue.empty()) {
			int const id = NormalQueue.front().first;
			NormalQueue.erase(NormalQueue.begin());
			return(id);
		}
		return(-1);
	}
};

enum class ActionParamCode : int {
	Other = 0,
	Team = 1,
	Trigger = 2,
	Tag = 3,
	TeamAndTime = 4,
	Speech = 5,
	Sound = 6,
	Theme = 7,
};

template<typename LookupFn>
inline int Resolve_Named_Action_Arg(char const * raw, LookupFn && lookup, int none_value)
{
	if (raw == nullptr) {
		return(none_value);
	}
	std::string_view const trimmed = Trim_Ascii(raw);
	if (trimmed.empty() || Equals_Ignore_Case(trimmed, "none") || Equals_Ignore_Case(trimmed, "<none>")) {
		return(none_value);
	}
	std::string copy(trimmed);
	return(lookup(copy.c_str()));
}

}
