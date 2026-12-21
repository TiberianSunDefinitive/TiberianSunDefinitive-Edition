#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace IniCompose {

inline constexpr int MAX_DEPTH = 32;
inline constexpr int MAX_LOADS = 256;
inline constexpr size_t MAX_SOURCE_BYTES = 16u * 1024u * 1024u;

enum class PathStatus : uint8_t {
	Valid,
	Empty,
	AbsoluteOrDrive,
	UncPath,
	Traversal,
	InvalidChars,
};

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

inline PathStatus Normalize_Relative_Path(
	std::string_view raw,
	std::string & out_logical,
	std::string & out_identity)
{
	out_logical.clear();
	out_identity.clear();

	std::string_view const trimmed = Trim_Ascii(raw);
	if (trimmed.empty()) {
		return(PathStatus::Empty);
	}

	if (trimmed.size() >= 2 &&
		((trimmed[0] == '\\' && trimmed[1] == '\\') || (trimmed[0] == '/' && trimmed[1] == '/'))) {
		return(PathStatus::UncPath);
	}
	if (trimmed[0] == '/' || trimmed[0] == '\\') {
		return(PathStatus::AbsoluteOrDrive);
	}

	for (char ch : trimmed) {
		unsigned char const uch = static_cast<unsigned char>(ch);
		if (uch < 0x20 || uch == 0x7F) {
			return(PathStatus::InvalidChars);
		}
		if (ch == ':') {
			return(PathStatus::AbsoluteOrDrive);
		}
	}

	std::string normalized;
	normalized.reserve(trimmed.size());
	for (char ch : trimmed) {
		normalized.push_back(ch == '\\' ? '/' : ch);
	}

	if (normalized.back() == '/') {
		return(PathStatus::InvalidChars);
	}

	size_t start = 0;
	while (start <= normalized.size()) {
		size_t const slash = normalized.find('/', start);
		std::string_view const segment = (slash == std::string::npos)
			? std::string_view(normalized).substr(start)
			: std::string_view(normalized).substr(start, slash - start);
		if (segment.empty()) {
			return(PathStatus::InvalidChars);
		}
		if (segment == "." || segment == "..") {
			return(PathStatus::Traversal);
		}
		if (slash == std::string::npos) {
			break;
		}
		start = slash + 1;
	}

	out_logical = normalized;
	out_identity.reserve(normalized.size());
	for (char ch : normalized) {
		out_identity.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
	}
	return(PathStatus::Valid);
}

enum class BudgetStatus : uint8_t {
	Ok,
	DepthExceeded,
	CycleDetected,
	LoadLimitExceeded,
	ByteLimitExceeded,
};

struct Budget {
	int MaxDepth = MAX_DEPTH;
	int MaxLoads = MAX_LOADS;
	size_t MaxBytes = MAX_SOURCE_BYTES;
	int LoadsUsed = 0;
	size_t BytesUsed = 0;
	std::vector<std::string> ActiveStack;

	BudgetStatus Check_Enter(int depth, std::string const & identity) const
	{
		if (std::find(ActiveStack.begin(), ActiveStack.end(), identity) != ActiveStack.end()) {
			return(BudgetStatus::CycleDetected);
		}
		if (depth >= MaxDepth) {
			return(BudgetStatus::DepthExceeded);
		}
		if (LoadsUsed >= MaxLoads) {
			return(BudgetStatus::LoadLimitExceeded);
		}
		return(BudgetStatus::Ok);
	}

	BudgetStatus Consume_Source(size_t bytes)
	{
		if (LoadsUsed >= MaxLoads) {
			return(BudgetStatus::LoadLimitExceeded);
		}
		if (bytes > MaxBytes || BytesUsed > MaxBytes - bytes) {
			return(BudgetStatus::ByteLimitExceeded);
		}
		LoadsUsed++;
		BytesUsed += bytes;
		return(BudgetStatus::Ok);
	}

	void Push(std::string const & identity)
	{
		ActiveStack.push_back(identity);
	}

	void Pop(void)
	{
		if (!ActiveStack.empty()) {
			ActiveStack.pop_back();
		}
	}
};

enum class EntryOrigin : uint8_t {
	Host = 0,
	Inherited = 1,
	Included = 2,
};

inline constexpr bool Should_Save_Host_Entry(EntryOrigin origin, bool edited_in_host)
{
	return(origin == EntryOrigin::Host || edited_in_host);
}

inline constexpr bool Is_Overlay_Forced(EntryOrigin /*origin*/, bool edited_in_host, bool had_overlay_value)
{
	return(edited_in_host && had_overlay_value);
}

}
