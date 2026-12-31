// SPDX-License-Identifier: MIT
// Companion out-of-process Discord Social SDK bridge for Tiberian Sun.
// Communicates with Game.exe over UTF-8 JSON-lines stdio pipes so the
// proprietary Discord Social SDK runtime stays isolated from the GPL engine.

#define DISCORDPP_IMPLEMENTATION
#include <discordpp.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <wincrypt.h>

#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

using SteadyClock = std::chrono::steady_clock;

// -----------------------------------------------------------------------------
// Minimal UTF-8 JSON serializer and parser
// -----------------------------------------------------------------------------

std::string JsonEscape(std::string_view input)
{
    std::string out;
    out.reserve(input.size() + 8);
    for (unsigned char c : input) {
        switch (c) {
        case '\"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

std::string JsonQuote(std::string_view input)
{
    std::string out;
    out.reserve(input.size() + 10);
    out.push_back('\"');
    out += JsonEscape(input);
    out.push_back('\"');
    return out;
}

std::string JsonBool(bool v)
{
    return v ? "true" : "false";
}

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolVal = false;
    int64_t intVal = 0;
    uint64_t uintVal = 0;
    bool hasUint = false;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::unordered_map<std::string, JsonValue> objVal;

    JsonValue const* Find(std::string const& key) const
    {
        if (type != Type::Object) return nullptr;
        auto it = objVal.find(key);
        return it != objVal.end() ? &it->second : nullptr;
    }

    std::string GetString(std::string const& key, std::string const& fallback = {}) const
    {
        JsonValue const* v = Find(key);
        if (!v) return fallback;
        if (v->type == Type::String) return v->strVal;
        if (v->type == Type::Number) return std::to_string(v->intVal);
        if (v->type == Type::Bool) return v->boolVal ? "true" : "false";
        return fallback;
    }

    int64_t GetInt(std::string const& key, int64_t fallback = 0) const
    {
        JsonValue const* v = Find(key);
        if (!v) return fallback;
        if (v->type == Type::Number) return v->intVal;
        if (v->type == Type::String && !v->strVal.empty()) {
            try { return std::stoll(v->strVal); } catch (...) { return fallback; }
        }
        return fallback;
    }

    uint64_t GetUInt64(std::string const& key, uint64_t fallback = 0) const
    {
        JsonValue const* v = Find(key);
        if (!v) return fallback;
        if (v->type == Type::Number && v->hasUint) return v->uintVal;
        if (v->type == Type::Number && v->intVal >= 0) return static_cast<uint64_t>(v->intVal);
        if (v->type == Type::String && !v->strVal.empty()) {
            try { return std::stoull(v->strVal); } catch (...) { return fallback; }
        }
        return fallback;
    }

    bool GetBool(std::string const& key, bool fallback = false) const
    {
        JsonValue const* v = Find(key);
        if (!v) return fallback;
        if (v->type == Type::Bool) return v->boolVal;
        if (v->type == Type::Number) return v->intVal != 0;
        if (v->type == Type::String) {
            return v->strVal == "true" || v->strVal == "1";
        }
        return fallback;
    }

    std::unordered_map<std::string, std::string> GetStringMap(std::string const& key) const
    {
        std::unordered_map<std::string, std::string> result;
        JsonValue const* v = Find(key);
        if (!v || v->type != Type::Object) return result;
        for (auto const& [k, item] : v->objVal) {
            if (item.type == Type::String) {
                result[k] = item.strVal;
            } else if (item.type == Type::Number) {
                result[k] = std::to_string(item.intVal);
            } else if (item.type == Type::Bool) {
                result[k] = item.boolVal ? "true" : "false";
            }
        }
        return result;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view text) : src_(text) {}

    bool Parse(JsonValue& out)
    {
        SkipWs();
        if (!ParseValue(out, 0)) return false;
        SkipWs();
        return pos_ == src_.size();
    }

private:
    static constexpr int kMaxDepth = 32;
    std::string_view src_;
    size_t pos_ = 0;

    void SkipWs()
    {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
    }

    bool Consume(char c)
    {
        if (pos_ < src_.size() && src_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    static void AppendUtf8(std::string& dst, uint32_t cp)
    {
        if (cp <= 0x7F) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            dst.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            dst.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            dst.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            dst.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            dst.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0x10FFFF) {
            dst.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            dst.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            dst.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            dst.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool ParseHex4(uint32_t& value)
    {
        if (pos_ + 4 > src_.size()) return false;
        value = 0;
        for (int i = 0; i < 4; ++i) {
            char ch = src_[pos_++];
            value <<= 4;
            if (ch >= '0' && ch <= '9') value |= static_cast<uint32_t>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') value |= static_cast<uint32_t>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') value |= static_cast<uint32_t>(ch - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool ParseString(std::string& out)
    {
        if (!Consume('\"')) return false;
        out.clear();
        while (pos_ < src_.size()) {
            char ch = src_[pos_++];
            if (ch == '\"') return true;
            if (ch == '\\') {
                if (pos_ >= src_.size()) return false;
                char esc = src_[pos_++];
                switch (esc) {
                case '\"': out.push_back('\"'); break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/'); break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!ParseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= src_.size() &&
                        src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                        size_t saved = pos_;
                        pos_ += 2;
                        uint32_t low = 0;
                        if (ParseHex4(low) && low >= 0xDC00 && low <= 0xDFFF) {
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                        } else {
                            pos_ = saved;
                        }
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: return false;
                }
            } else {
                out.push_back(ch);
            }
        }
        return false;
    }

    bool ParseValue(JsonValue& out, int depth)
    {
        if (depth > kMaxDepth) return false;
        SkipWs();
        if (pos_ >= src_.size()) return false;

        char ch = src_[pos_];
        if (ch == '\"') {
            out = JsonValue{};
            out.type = JsonValue::Type::String;
            return ParseString(out.strVal);
        }
        if (ch == '{') {
            return ParseObject(out, depth + 1);
        }
        if (ch == '[') {
            return ParseArray(out, depth + 1);
        }
        if (src_.substr(pos_, 4) == "true") {
            pos_ += 4;
            out = JsonValue{};
            out.type = JsonValue::Type::Bool;
            out.boolVal = true;
            return true;
        }
        if (src_.substr(pos_, 5) == "false") {
            pos_ += 5;
            out = JsonValue{};
            out.type = JsonValue::Type::Bool;
            out.boolVal = false;
            return true;
        }
        if (src_.substr(pos_, 4) == "null") {
            pos_ += 4;
            out = JsonValue{};
            out.type = JsonValue::Type::Null;
            return true;
        }
        if (ch == '-' || (ch >= '0' && ch <= '9')) {
            return ParseNumber(out);
        }
        return false;
    }

    bool ParseNumber(JsonValue& out)
    {
        size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        bool digits = false;
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
            digits = true;
            ++pos_;
        }
        if (!digits) return false;
        bool isFloat = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                ++pos_;
            }
        }
        std::string token(src_.substr(start, pos_ - start));
        out = JsonValue{};
        out.type = JsonValue::Type::Number;
        try {
            if (isFloat) {
                double d = std::stod(token);
                out.intVal = static_cast<int64_t>(d);
                if (d >= 0.0) {
                    out.uintVal = static_cast<uint64_t>(d);
                    out.hasUint = true;
                }
            } else if (!token.empty() && token[0] == '-') {
                out.intVal = std::stoll(token);
            } else {
                out.uintVal = std::stoull(token);
                out.hasUint = true;
                out.intVal = static_cast<int64_t>(out.uintVal);
            }
        } catch (...) {
            return false;
        }
        return true;
    }

    bool ParseArray(JsonValue& out, int depth)
    {
        if (!Consume('[')) return false;
        out = JsonValue{};
        out.type = JsonValue::Type::Array;
        SkipWs();
        if (Consume(']')) return true;
        while (true) {
            JsonValue elem;
            if (!ParseValue(elem, depth)) return false;
            out.arrVal.push_back(std::move(elem));
            SkipWs();
            if (Consume(']')) return true;
            if (!Consume(',')) return false;
        }
    }

    bool ParseObject(JsonValue& out, int depth)
    {
        if (!Consume('{')) return false;
        out = JsonValue{};
        out.type = JsonValue::Type::Object;
        SkipWs();
        if (Consume('}')) return true;
        while (true) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (!Consume(':')) return false;
            JsonValue val;
            if (!ParseValue(val, depth)) return false;
            out.objVal[std::move(key)] = std::move(val);
            SkipWs();
            if (Consume('}')) return true;
            if (!Consume(',')) return false;
        }
    }
};

// -----------------------------------------------------------------------------
// Auth file persistence (`Profiles\discord_auth.ini`)
// -----------------------------------------------------------------------------

struct SavedAuthTokens {
    std::string accessToken;
    std::string refreshToken;
    discordpp::AuthorizationTokenType tokenType = discordpp::AuthorizationTokenType::Bearer;
    int64_t expiresAt = 0;
    bool saveFailed = false;   // The rewrite of an old file did not work.
};

int64_t NowEpochSeconds()
{
    return static_cast<int64_t>(std::time(nullptr));
}

std::string TrimAscii(std::string_view s)
{
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return std::string(s.substr(start, end - start));
}

std::filesystem::path Utf8ToPath(std::string_view utf8)
{
    std::u8string u8(reinterpret_cast<char8_t const*>(utf8.data()), utf8.size());
    return std::filesystem::path(u8);
}

// The two sign-in values are stored as this mark and the base64 of their protected bytes.
constexpr std::string_view kProtectedMark = "dpapi1:";
constexpr char const* kNotSavedText = "The Discord sign-in could not be saved; sign in again in Options after the next start.";

// Only the current Windows user on this computer can open the result. Empty means it could not be protected.
std::string ProtectValue(std::string const& plain)
{
    DATA_BLOB in{ static_cast<DWORD>(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.data())) };
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"discord-bridge", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    DWORD const flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    DWORD size = 0;
    std::string text;
    if (CryptBinaryToStringA(out.pbData, out.cbData, flags, nullptr, &size) && size > 0) {
        text.resize(size);
        if (CryptBinaryToStringA(out.pbData, out.cbData, flags, text.data(), &size)) {
            text.resize(size);
            text.insert(0, kProtectedMark);
        } else {
            text.clear();
        }
    }
    LocalFree(out.pbData);
    return text;
}

// Empty when the value is not a protected one, is damaged, or belongs to another user or computer.
std::string UnprotectValue(std::string const& stored)
{
    if (stored.compare(0, kProtectedMark.size(), kProtectedMark) != 0) return {};
    char const* text = stored.c_str() + kProtectedMark.size();
    DWORD const length = static_cast<DWORD>(stored.size() - kProtectedMark.size());
    DWORD size = 0;
    if (length == 0 || !CryptStringToBinaryA(text, length, CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr) || size == 0) return {};
    std::vector<BYTE> bytes(size);
    if (!CryptStringToBinaryA(text, length, CRYPT_STRING_BASE64, bytes.data(), &size, nullptr, nullptr)) return {};
    DATA_BLOB in{ size, bytes.data() };
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    std::string plain(reinterpret_cast<char const*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return plain;
}

std::filesystem::path AuthTempPath(std::filesystem::path path)
{
    path += ".new";
    return path;
}

void ClearAuthTokens(std::string const& path)
{
    if (path.empty()) return;
    try {
        std::filesystem::path filePath = Utf8ToPath(path);
        std::error_code ec;
        std::filesystem::remove(filePath, ec);
        std::filesystem::remove(AuthTempPath(filePath), ec);
    } catch (...) {
    }
}

// Writes a new file and puts it in place of the old one. A file that could not be replaced is removed if it can be.
bool SaveAuthTokens(std::string const& path, SavedAuthTokens const& tokens)
{
    if (path.empty()) return false;
    try {
        std::string const access = tokens.accessToken.empty() ? std::string() : ProtectValue(tokens.accessToken);
        std::string const refresh = tokens.refreshToken.empty() ? std::string() : ProtectValue(tokens.refreshToken);
        if (access.empty() != tokens.accessToken.empty() || refresh.empty() != tokens.refreshToken.empty()) {
            ClearAuthTokens(path);
            return false;
        }
        std::filesystem::path filePath = Utf8ToPath(path);
        if (filePath.has_parent_path()) {
            std::filesystem::create_directories(filePath.parent_path());
        }
        std::filesystem::path const tempPath = AuthTempPath(filePath);
        bool written = false;
        {
            std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
            if (out.is_open()) {
                out << "[DiscordAuth]\r\n";
                out << "Version=2\r\n";
                if (!access.empty()) {
                    out << "AccessToken=" << access << "\r\n";
                }
                if (!refresh.empty()) {
                    out << "RefreshToken=" << refresh << "\r\n";
                }
                out << "TokenType=" << (tokens.tokenType == discordpp::AuthorizationTokenType::User ? "0" : "1") << "\r\n";
                if (tokens.expiresAt > 0) {
                    out << "ExpiresAt=" << tokens.expiresAt << "\r\n";
                }
                out.flush();
                written = out.good();
            }
        }
        // Another program may hold either file for a moment.
        for (int attempt = 0; written && attempt < 10; ++attempt) {
            if (attempt > 0) Sleep(50);
            if (MoveFileExW(tempPath.c_str(), filePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                return true;
            }
        }
        ClearAuthTokens(path);
        return false;
    } catch (...) {
        return false;
    }
}

// A file from an earlier build holds the values readable: it is taken over and rewritten protected.
// Values that cannot be opened count as not signed in.
SavedAuthTokens LoadAuthTokens(std::string const& path)
{
    SavedAuthTokens result;
    if (path.empty()) return result;

    bool isProtected = false;
    {
        std::ifstream in(Utf8ToPath(path), std::ios::binary);
        if (!in.is_open()) return result;

        std::string line;
        bool inSection = false;
        while (std::getline(in, line)) {
            std::string trimmed = TrimAscii(line);
            if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') continue;
            if (trimmed.front() == '[' && trimmed.back() == ']') {
                inSection = (trimmed == "[DiscordAuth]");
                continue;
            }
            if (!inSection) continue;
            size_t eq = trimmed.find('=');
            if (eq == std::string::npos) continue;
            std::string key = TrimAscii(trimmed.substr(0, eq));
            std::string val = TrimAscii(trimmed.substr(eq + 1));
            if (key == "Version") {
                isProtected = true;
            } else if (key == "AccessToken") {
                result.accessToken = val;
            } else if (key == "RefreshToken") {
                result.refreshToken = val;
            } else if (key == "TokenType") {
                if (val == "0") result.tokenType = discordpp::AuthorizationTokenType::User;
                else result.tokenType = discordpp::AuthorizationTokenType::Bearer;
            } else if (key == "ExpiresAt" && !val.empty()) {
                try { result.expiresAt = std::stoll(val); } catch (...) { result.expiresAt = 0; }
            }
        }
    }

    // A protected value in a file that lost its version line is still opened as one.
    if (result.accessToken.starts_with(kProtectedMark) || result.refreshToken.starts_with(kProtectedMark)) {
        isProtected = true;
    }
    if (isProtected) {
        std::string const access = UnprotectValue(result.accessToken);
        std::string const refresh = UnprotectValue(result.refreshToken);
        if (access.empty() != result.accessToken.empty() || refresh.empty() != result.refreshToken.empty()) {
            return SavedAuthTokens{};
        }
        result.accessToken = access;
        result.refreshToken = refresh;
    } else if (!result.accessToken.empty() || !result.refreshToken.empty()) {
        result.saveFailed = !SaveAuthTokens(path, result);
    }
    return result;
}

// -----------------------------------------------------------------------------
// Formatting helpers for Discord SDK types
// -----------------------------------------------------------------------------

char const* SeverityName(discordpp::LoggingSeverity s)
{
    switch (s) {
    case discordpp::LoggingSeverity::Verbose: return "verbose";
    case discordpp::LoggingSeverity::Info: return "info";
    case discordpp::LoggingSeverity::Warning: return "warning";
    case discordpp::LoggingSeverity::Error: return "error";
    case discordpp::LoggingSeverity::None: return "none";
    }
    return "unknown";
}

char const* UserStatusName(discordpp::StatusType s)
{
    switch (s) {
    case discordpp::StatusType::Online: return "online";
    case discordpp::StatusType::Offline: return "offline";
    case discordpp::StatusType::Blocked: return "blocked";
    case discordpp::StatusType::Idle: return "idle";
    case discordpp::StatusType::Dnd: return "dnd";
    case discordpp::StatusType::Invisible: return "invisible";
    case discordpp::StatusType::Streaming: return "streaming";
    case discordpp::StatusType::Unknown: return "unknown";
    }
    return "unknown";
}

char const* ErrorTypeName(discordpp::ErrorType t)
{
    switch (t) {
    case discordpp::ErrorType::None: return "none";
    case discordpp::ErrorType::NetworkError: return "network_error";
    case discordpp::ErrorType::HTTPError: return "http_error";
    case discordpp::ErrorType::ClientNotReady: return "client_not_ready";
    case discordpp::ErrorType::Disabled: return "disabled";
    case discordpp::ErrorType::ClientDestroyed: return "client_destroyed";
    default: return "error";
    }
}

std::string FormatResultError(discordpp::ClientResult const& result)
{
    std::ostringstream oss;
    std::string err = result.Error();
    if (!err.empty()) {
        oss << err;
    } else {
        oss << result.ToString();
    }
    if (result.Type() == discordpp::ErrorType::HTTPError) {
        int status = static_cast<int>(result.Status());
        int code = result.ErrorCode();
        if (status > 0) oss << " (HTTP " << status;
        if (code != 0) oss << ", code " << code;
        if (status > 0) oss << ")";
        std::string body = result.ResponseBody();
        if (!body.empty()) {
            if (body.size() > 220) body.resize(220);
            oss << " [" << body << "]";
        }
    }
    std::string text = oss.str();
    for (char& ch : text) {
        if (ch == '\r' || ch == '\n') ch = ' ';
    }
    if (text.find("redirect") != std::string::npos ||
        text.find("invalid_client") != std::string::npos ||
        text.find("unauthorized_client") != std::string::npos ||
        text.find("oauth") != std::string::npos) {
        text += " -- Check Discord Developer Portal OAuth2 (Public Client & local redirect enabled).";
    }
    return text;
}

std::string BuildLaunchCommand(std::string const& gameExe, std::string const& launchArgs)
{
    if (gameExe.empty()) return {};
    std::string cmd = "\"" + gameExe + "\"";
    if (!launchArgs.empty()) {
        cmd += " ";
        cmd += launchArgs;
    }
    return cmd;
}

std::string UrlEncode(std::string_view input)
{
    static char const kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 3);
    for (unsigned char c : input) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0F]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

std::string UrlDecode(std::string_view input)
{
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '+') {
            out.push_back(' ');
        } else if (input[i] == '%' && i + 2 < input.size()) {
            int hi = hexVal(input[i + 1]);
            int lo = hexVal(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
            out.push_back(input[i]);
        } else {
            out.push_back(input[i]);
        }
    }
    return out;
}

std::string GenerateRandomHex(size_t numBytes)
{
    static char const kHex[] = "0123456789abcdef";
    std::vector<unsigned char> buf(numBytes, 0);
    if (BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(buf.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        uint64_t seed = static_cast<uint64_t>(GetTickCount64()) ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 32);
        for (size_t i = 0; i < buf.size(); ++i) {
            seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
            buf[i] = static_cast<unsigned char>((seed >> 56) & 0xFF);
        }
    }
    std::string out;
    out.reserve(numBytes * 2);
    for (unsigned char b : buf) {
        out.push_back(kHex[(b >> 4) & 0x0F]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

bool ContainsAsciiInsensitive(std::string_view haystack, std::string_view needle)
{
    if (needle.empty() || haystack.size() < needle.size()) return false;
    for (size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(haystack[i + j])) !=
                std::tolower(static_cast<unsigned char>(needle[j]))) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

bool ShouldFallbackToBrowserOAuth(discordpp::ClientResult const& res, std::string const& errText)
{
    if (res.ErrorCode() == 5000) return true;
    return ContainsAsciiInsensitive(errText, "redirect_uri") ||
           ContainsAsciiInsensitive(errText, "invalid_request");
}

struct BrowserAuthOutcome {
    bool completed = false;
    bool canceled = false;
    std::string code;
    std::string redirectUri;
    std::string verifier;
    std::string error;
};

// -----------------------------------------------------------------------------
// Bridge Runtime
// -----------------------------------------------------------------------------

struct BridgeConfig {
    bool selfTest = false;
    uint64_t appId = 0;
    int32_t gamePid = 0;
    std::string gameExe;
    std::string launchArgs;
    std::string authFile;
};

bool IsInviteParty(std::string_view id)
{
    return id.size() == 28 && (id.starts_with("tse-") || id.starts_with("tsc-")) &&
        id.find_first_not_of("0123456789abcdef", 4) == id.npos;
}

// Game.exe validates the full ticket, including the embedded version, rules and server list.
bool IsInviteTicket(std::string_view text)
{
    if (text.starts_with("TSJ2C-")) {
        if (text.size() != 81 || text[38] != '-' || text[47] != '-' || text[56] != '-' ||
            text[64] != '-' || text[57] == '0') return false;
        constexpr auto hex = "0123456789abcdef";
        return text.substr(6,32).find_first_not_of(hex) == text.npos &&
            text.substr(39,8).find_first_not_of(hex) == text.npos &&
            text.substr(48,8).find_first_not_of(hex) == text.npos &&
            text.substr(57,7).find_first_not_of("0123456789") == text.npos &&
            text.find_first_not_of(hex, 65) == text.npos;
    }
    return text.size() >= 84 && text.size() <= 89 && text.size() != 87 &&
        text.starts_with("TSJ1E-") &&
        text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_", 6) == text.npos;
}

struct CachedPresence {
    bool active = false;
    std::string details;
    std::string state;
    uint64_t startTs = 0;
    std::string partyId;
    int32_t partySize = 0;
    int32_t partyMax = 0;
    std::string joinSecret;
    std::string largeImage;
    std::string largeText;
    std::string smallImage;
    std::string smallText;
};

class DiscordBridge {
public:
    explicit DiscordBridge(BridgeConfig cfg) : cfg_(std::move(cfg)) {}

    ~DiscordBridge()
    {
        StopBrowserAuth();
        if (parentHandle_) {
            CloseHandle(parentHandle_);
            parentHandle_ = nullptr;
        }
    }

    int RunSelfTest()
    {
        constexpr std::string_view room = "TSJ2C-0123456789abcdef0123456789abcdef-00000001-00000002-1234567-0123456789abcdef";
        if (!IsInviteParty("tsc-0123456789abcdef01234567") || !IsInviteParty("tse-0123456789abcdef01234567") ||
            IsInviteParty("tsl-0123456789abcdef01234567") || !IsInviteTicket(room) ||
            IsInviteTicket(room.substr(0, 80)) || IsInviteTicket("TSJ1C-0123456789abcdef0123456789abcdef-00000001-00000002") ||
            IsInviteTicket("TSJ1P-" + std::string(80, 'a')) || !IsInviteTicket("TSJ1E-" + std::string(80, 'a'))) {
            std::fprintf(stderr, "Discord invitation format self-test failed.\n");
            return 1;
        }
        client_ = std::make_unique<discordpp::Client>();
        if (cfg_.appId != 0) {
            client_->SetApplicationId(cfg_.appId);
        }
        int32_t maj = discordpp::Client::GetVersionMajor();
        int32_t min = discordpp::Client::GetVersionMinor();
        int32_t pat = discordpp::Client::GetVersionPatch();
        std::string hash = discordpp::Client::GetVersionHash();
        std::printf(
            "discord-bridge --self-test ok (Discord Social SDK %d.%d.%d %s)\n",
            maj, min, pat, hash.c_str());
        std::fflush(stdout);
        client_.reset();
        return 0;
    }

    int RunLive()
    {
        if (cfg_.gamePid > 0) {
            parentHandle_ = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(cfg_.gamePid));
        }

        client_ = std::make_unique<discordpp::Client>();
        if (cfg_.appId != 0) {
            client_->SetApplicationId(cfg_.appId);
        }
        if (cfg_.gamePid > 0) {
            client_->SetGameWindowPid(cfg_.gamePid);
        }
        if (cfg_.appId != 0 && !cfg_.gameExe.empty()) {
            std::string launchCmd = BuildLaunchCommand(cfg_.gameExe, cfg_.launchArgs);
            bool regOk = client_->RegisterLaunchCommand(cfg_.appId, launchCmd);
            EmitLog("info", std::string("RegisterLaunchCommand ") + (regOk ? "ok" : "failed") + ": " + launchCmd);
        }

        InstallCallbacks();

        // Start non-blocking stdin reader thread.
        std::thread reader([this]() {
            std::string line;
            while (std::getline(std::cin, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (!line.empty()) {
                    std::lock_guard<std::mutex> lock(inMutex_);
                    inQueue_.push_back(std::move(line));
                }
            }
            stdinClosed_.store(true);
        });

        EmitLine(
            std::string("{\"type\":\"bridge_ready\",\"app_id\":") + JsonQuote(std::to_string(cfg_.appId)) +
            ",\"sdk_version\":\"" + std::to_string(discordpp::Client::GetVersionMajor()) + "." +
            std::to_string(discordpp::Client::GetVersionMinor()) + "." +
            std::to_string(discordpp::Client::GetVersionPatch()) + "\"}");

        // Attempt silent session restore from saved auth file if present.
        SavedAuthTokens saved = LoadAuthTokens(cfg_.authFile);
        cachedAccessToken_ = saved.accessToken;
        cachedRefreshToken_ = saved.refreshToken;
        cachedTokenType_ = saved.tokenType;
        cachedExpiresAt_ = saved.expiresAt;
        if (saved.saveFailed) {
            EmitLog("warning", kNotSavedText);
        }
        // A saved access token that is still valid is used as it is: a refresh spends both saved
        // tokens, so it only runs once the access token has expired (or the SDK says it is about to).
        int64_t const nowEpoch = NowEpochSeconds();
        bool const hasValidAccess = !saved.accessToken.empty() &&
            (saved.expiresAt == 0 || nowEpoch + 120 < saved.expiresAt);
        EmitLog("info", std::string("Saved Discord session: access ") +
            (saved.accessToken.empty() ? "none" : (hasValidAccess ? "valid" : "expired")) +
            (saved.expiresAt > nowEpoch ? " (" + std::to_string((saved.expiresAt - nowEpoch) / 3600) + " h left)" : std::string()) +
            ", refresh " + (saved.refreshToken.empty() ? "none" : "present"));
        if (cfg_.appId != 0 && hasValidAccess) {
            RestoreSavedAccessToken(saved);
        } else if (cfg_.appId != 0 && !saved.refreshToken.empty()) {
            StartTokenRefresh(saved.refreshToken, false, false);
        } else {
            EmitAuthState("disconnected", false, false, 0, "", "", "Not connected to Discord account");
        }

        // Also query if the desktop Discord client has a logged-in user (no OAuth required for basic desktop presence).
        if (cfg_.appId != 0) {
            client_->GetDiscordClientConnectedUser(
                cfg_.appId,
                [this](discordpp::ClientResult const& res, std::optional<discordpp::UserHandle> user) {
                    if (res.Successful() && user.has_value()) {
                        EmitLine(
                            std::string("{\"type\":\"desktop_user\",\"user_id\":") +
                            JsonQuote(std::to_string(user->Id())) +
                            ",\"username\":" + JsonQuote(user->Username()) +
                            ",\"display_name\":" + JsonQuote(user->DisplayName()) + "}");
                    }
                });
        }

        while (!stopRequested_.load()) {
            if (stdinClosed_.load() || IsParentDead()) {
                break;
            }

            DrainCommands();
            DrainBrowserAuth();
            discordpp::RunCallbacks();

            if (mmActive_) {
                InspectMatchLobby();
            }
            if (roomSyncPending_ && sdkReady_ && !roomJoinInFlight_ && SteadyClock::now() >= roomRetryNotBefore_) {
                JoinOrSyncRoomLobby();
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }

        // Graceful shutdown cleanup.
        ResetInviteSession();
        StopBrowserAuth();
        if (mmActive_ && mmLobbyId_ != 0) {
            client_->LeaveLobby(mmLobbyId_, [](discordpp::ClientResult const&) {});
            mmLobbyId_ = 0;
            mmActive_ = false;
        }
        if (roomLobbyId_ != 0) {
            client_->LeaveLobby(roomLobbyId_, [](discordpp::ClientResult const&) {});
            roomLobbyId_ = 0;
        }
        if (cachedPresence_.active && sdkReady_) {
            client_->ClearRichPresence();
        }
        discordpp::RunCallbacks();
        client_.reset();

        if (reader.joinable()) {
            // Standard input may still be blocked inside getline if exiting via parent PID death;
            // closing handle or detaching avoids hanging shutdown after Game.exe dies.
            if (stdinClosed_.load()) {
                reader.join();
            } else {
                reader.detach();
            }
        }
        return 0;
    }

private:
    BridgeConfig cfg_;
    std::unique_ptr<discordpp::Client> client_;
    HANDLE parentHandle_ = nullptr;

    std::mutex outMutex_;
    std::mutex inMutex_;
    std::vector<std::string> inQueue_;
    std::atomic<bool> stdinClosed_{false};
    std::atomic<bool> stopRequested_{false};

    // Auth & connection state
    bool sdkReady_ = false;
    bool authInFlight_ = false;
    bool isProvisional_ = false;
    uint64_t currentUserId_ = 0;
    std::string currentUsername_;
    std::string currentDisplayName_;
    std::string cachedAccessToken_;
    std::string cachedRefreshToken_;
    discordpp::AuthorizationTokenType cachedTokenType_ = discordpp::AuthorizationTokenType::Bearer;
    int64_t cachedExpiresAt_ = 0;

    // Browser loopback OAuth2 PKCE fallback (used when Discord IPC RPC rejects omitted redirect_uri)
    std::atomic<bool> browserAuthCancel_{false};
    std::atomic<bool> browserAuthReady_{false};
    std::mutex browserAuthMutex_;
    BrowserAuthOutcome browserAuthOutcome_;
    std::thread browserAuthThread_;

    // Presence state (re-submitted when Status transitions to Ready)
    CachedPresence cachedPresence_;
    bool disableImageAssets_ = false;
    bool presenceInFlight_ = false;
    bool presenceResubmitQueued_ = false;
    bool partyPublished_ = false;
    uint64_t partyGeneration_ = 0;
    uint64_t connectionGeneration_ = 0;

    struct PendingOutgoingInvite {
        uint64_t userId = 0;
        std::string partyId;
        uint64_t generation = 0;
        std::string content;
        bool retriedAfterMissing = false;
    };
    std::vector<PendingOutgoingInvite> queuedOutgoingInvites_;

    // An answer must match one invite, even if the same friend sends another.
    std::unordered_map<std::string, discordpp::ActivityInvite> pendingInvites_;

    // Matchmaking (`TSMM1-...`)
    bool mmActive_ = false;
    std::string mmSecret_;
    uint64_t mmLobbyId_ = 0;
    bool mmJoinPending_ = false;
    bool mmHostRequested_ = false;
    bool mmHostPublished_ = false;
    bool mmMatchEmitted_ = false;
    uint32_t mmHostWaitMs_ = 5000;
    SteadyClock::time_point mmStartTime_{};
    std::unordered_map<std::string, std::string> mmMemberMeta_;

    // Active room lobby (`TSRL2...`)
    std::string roomSecret_;
    std::string activeRoomSecret_;
    uint64_t roomLobbyId_ = 0;
    bool roomIsHost_ = false;
    bool roomJoinInFlight_ = false;
    bool roomSyncPending_ = false;
    SteadyClock::time_point roomRetryNotBefore_{};

    bool IsParentDead() const
    {
        if (!parentHandle_) return false;
        return WaitForSingleObject(parentHandle_, 0) == WAIT_OBJECT_0;
    }

    void EmitLine(std::string const& jsonLine)
    {
        std::lock_guard<std::mutex> lock(outMutex_);
        std::fwrite(jsonLine.data(), 1, jsonLine.size(), stdout);
        std::fwrite("\n", 1, 1, stdout);
        std::fflush(stdout);
    }

    void EmitLog(char const* level, std::string const& message)
    {
        if (ContainsAsciiInsensitive(message, "TSJ1") || ContainsAsciiInsensitive(message, "TSJ2")) return;
        EmitLine(
            std::string("{\"type\":\"sdk_log\",\"level\":") + JsonQuote(level) +
            ",\"message\":" + JsonQuote(message) + "}");
    }

    void EmitAuthState(
        char const* state,
        bool connected,
        bool provisional,
        uint64_t userId,
        std::string const& username,
        std::string const& displayName,
        std::string const& detail)
    {
        EmitLine(
            std::string("{\"type\":\"auth_state\",\"state\":") + JsonQuote(state) +
            ",\"connected\":" + JsonBool(connected) +
            ",\"provisional\":" + JsonBool(provisional) +
            ",\"user_id\":" + JsonQuote(userId ? std::to_string(userId) : "") +
            ",\"username\":" + JsonQuote(username) +
            ",\"display_name\":" + JsonQuote(displayName) +
            ",\"detail\":" + JsonQuote(detail) + "}");
    }

    void EmitAuthError(std::string const& stage, std::string const& errorMsg, int32_t code = 0, int32_t httpStatus = 0)
    {
        EmitLine(
            std::string("{\"type\":\"auth_error\",\"stage\":") + JsonQuote(stage) +
            ",\"message\":" + JsonQuote(errorMsg) +
            ",\"code\":" + std::to_string(code) +
            ",\"http_status\":" + std::to_string(httpStatus) + "}");
    }

    void InstallCallbacks()
    {
        client_->AddLogCallback(
            [this](std::string message, discordpp::LoggingSeverity severity) {
                while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
                    message.pop_back();
                }
                if (!message.empty() && !ContainsAsciiInsensitive(message, "invite") &&
                    !ContainsAsciiInsensitive(message, "activity") && !ContainsAsciiInsensitive(message, "join_secret")) {
                    EmitLog(SeverityName(severity), message);
                }
            },
            discordpp::LoggingSeverity::Warning);

        client_->SetStatusChangedCallback(
            [this](discordpp::Client::Status status, discordpp::Client::Error error, int32_t errorDetail) {
                std::string statusName = discordpp::Client::StatusToString(status);
                std::string errorName = discordpp::Client::ErrorToString(error);
                EmitLine(
                    std::string("{\"type\":\"status\",\"status\":") + std::to_string(static_cast<int>(status)) +
                    ",\"status_name\":" + JsonQuote(statusName) +
                    ",\"error\":" + std::to_string(static_cast<int>(error)) +
                    ",\"error_name\":" + JsonQuote(errorName) +
                    ",\"error_detail\":" + std::to_string(errorDetail) + "}");

                if (status == discordpp::Client::Status::Ready) {
                    sdkReady_ = true;
                    authInFlight_ = false;
                    if (auto user = client_->GetCurrentUserV2(); user.has_value()) {
                        currentUserId_ = user->Id();
                        currentUsername_ = user->Username();
                        currentDisplayName_ = user->DisplayName();
                        isProvisional_ = user->IsProvisional();
                    }
                    EmitAuthState(
                        "ready",
                        true,
                        isProvisional_,
                        currentUserId_,
                        currentUsername_,
                        currentDisplayName_,
                        "Connected");
                    if (cachedPresence_.active) {
                        SubmitCachedPresence();
                    }
                    EmitRelationships();
                    if (mmActive_ && mmLobbyId_ == 0 && !mmJoinPending_) {
                        JoinMatchLobby();
                    }
                    if (!roomSecret_.empty() && (roomLobbyId_ == 0 || activeRoomSecret_ != roomSecret_)) {
                        roomSyncPending_ = true;
                        JoinOrSyncRoomLobby();
                    }
                } else {
                    if (sdkReady_) ResetInviteSession();
                    sdkReady_ = false;
                    if (status == discordpp::Client::Status::Disconnected) {
                        authInFlight_ = false;
                        if (error != discordpp::Client::Error::None) {
                            EmitAuthError("connect", errorName + " (" + std::to_string(errorDetail) + ")", errorDetail, 0);
                        }
                        EmitAuthState(
                            error != discordpp::Client::Error::None ? "error" : "disconnected",
                            false,
                            false,
                            currentUserId_,
                            currentUsername_,
                            currentDisplayName_,
                            error != discordpp::Client::Error::None ? errorName : "Disconnected");
                    } else if (status == discordpp::Client::Status::Connecting ||
                               status == discordpp::Client::Status::Connected ||
                               status == discordpp::Client::Status::Reconnecting) {
                        EmitAuthState("connecting", false, isProvisional_, currentUserId_, currentUsername_, currentDisplayName_, statusName);
                    }
                }
            });

        client_->SetTokenExpirationCallback([this]() {
            if (!cachedRefreshToken_.empty() && cfg_.appId != 0) {
                StartTokenRefresh(cachedRefreshToken_, true, true);
            } else {
                EmitAuthError("token_expired", "Discord session expired; reconnect required.");
            }
        });

        client_->SetActivityJoinCallback([this](std::string joinSecret) {
            if (!IsInviteTicket(joinSecret)) return;
            EmitLine(
                std::string("{\"type\":\"activity_join\",\"secret\":") + JsonQuote(joinSecret) + "}");
        });

        client_->SetActivityInviteCreatedCallback([this](discordpp::ActivityInvite invite) {
            EmitInviteEvent("activity_invite_created", invite);
        });

        client_->SetActivityInviteUpdatedCallback([this](discordpp::ActivityInvite invite) {
            EmitInviteEvent("activity_invite_updated", invite);
        });

        client_->SetRelationshipCreatedCallback([this](uint64_t, bool) {
            if (sdkReady_) EmitRelationships();
        });
        client_->SetRelationshipDeletedCallback([this](uint64_t, bool) {
            if (sdkReady_) EmitRelationships();
        });
        client_->SetRelationshipGroupsUpdatedCallback([this](uint64_t) {
            if (sdkReady_) EmitRelationships();
        });
        client_->SetUserUpdatedCallback([this](uint64_t) {
            if (sdkReady_) EmitRelationships();
        });

        client_->SetLobbyCreatedCallback([this](uint64_t lobbyId) {
            if (mmActive_ && lobbyId == mmLobbyId_) InspectMatchLobby();
            if (lobbyId == roomLobbyId_) EmitRoomLobbyState();
        });
        client_->SetLobbyUpdatedCallback([this](uint64_t lobbyId) {
            if (mmActive_ && lobbyId == mmLobbyId_) InspectMatchLobby();
            if (lobbyId == roomLobbyId_) EmitRoomLobbyState();
        });
        client_->SetLobbyDeletedCallback([this](uint64_t lobbyId) {
            if (lobbyId == mmLobbyId_) {
                mmLobbyId_ = 0;
            }
            if (lobbyId == roomLobbyId_) {
                roomLobbyId_ = 0;
                activeRoomSecret_.clear();
                EmitLine(std::string("{\"type\":\"room_lobby_closed\",\"lobby_id\":") +
                         JsonQuote(std::to_string(lobbyId)) + "}");
            }
        });
        client_->SetLobbyMemberAddedCallback([this](uint64_t lobbyId, uint64_t) {
            if (mmActive_ && lobbyId == mmLobbyId_) InspectMatchLobby();
            if (lobbyId == roomLobbyId_) EmitRoomLobbyState();
        });
        client_->SetLobbyMemberRemovedCallback([this](uint64_t lobbyId, uint64_t) {
            if (mmActive_ && lobbyId == mmLobbyId_) InspectMatchLobby();
            if (lobbyId == roomLobbyId_) EmitRoomLobbyState();
        });
        client_->SetLobbyMemberUpdatedCallback([this](uint64_t lobbyId, uint64_t) {
            if (mmActive_ && lobbyId == mmLobbyId_) InspectMatchLobby();
            if (lobbyId == roomLobbyId_) EmitRoomLobbyState();
        });

        client_->SetMessageCreatedCallback([this](uint64_t messageId) {
            if (!roomLobbyId_) return;
            auto msg = client_->GetMessageHandle(messageId);
            if (!msg.has_value()) return;
            auto lobby = msg->Lobby();
            if (!lobby.has_value() || lobby->Id() != roomLobbyId_) return;
            std::string authorName = std::to_string(msg->AuthorId());
            if (auto author = msg->Author(); author.has_value()) {
                authorName = author->DisplayName();
            }
            EmitLine(
                std::string("{\"type\":\"room_lobby_chat\",\"lobby_id\":") +
                JsonQuote(std::to_string(roomLobbyId_)) +
                ",\"author_id\":" + JsonQuote(std::to_string(msg->AuthorId())) +
                ",\"author\":" + JsonQuote(authorName) +
                ",\"content\":" + JsonQuote(msg->Content()) +
                ",\"from_game\":" + JsonBool(msg->SentFromGame()) + "}");
        });
    }

    void EmitInviteEvent(char const* /*kind*/, discordpp::ActivityInvite const& invite)
    {
        if (!sdkReady_ || (invite.ApplicationId() && invite.ApplicationId() != cfg_.appId) ||
            !invite.SenderId() || !invite.MessageId()) return;
        std::string senderStr = std::to_string(invite.SenderId());
        std::string key = senderStr + ":" + std::to_string(invite.MessageId());
        pendingInvites_.erase(key);
        if (!IsInviteParty(invite.PartyId())) return;
        bool const request = invite.Type() == discordpp::ActivityActionTypes::JoinRequest;
        if (request) {
            if (!partyPublished_ || invite.PartyId() != cachedPresence_.partyId) return;
        } else if (invite.Type() != discordpp::ActivityActionTypes::Join) {
            return;
        }
        if (invite.IsValid()) pendingInvites_[key] = invite;

        std::string username;
        std::string displayName = senderStr;
        if (auto u = client_->GetUser(invite.SenderId()); u.has_value()) {
            username = u->Username();
            displayName = u->DisplayName();
        }

        if (request) {
            EmitLine(
                std::string("{\"type\":\"activity_join_request\",\"invite_key\":") + JsonQuote(key) +
                ",\"user_id\":" + JsonQuote(senderStr) +
                ",\"username\":" + JsonQuote(username) +
                ",\"display_name\":" + JsonQuote(displayName) +
                ",\"party_id\":" + JsonQuote(invite.PartyId()) +
                ",\"valid\":" + JsonBool(invite.IsValid()) + "}");
        } else {
            EmitLine(
                std::string("{\"type\":\"activity_invite\",\"invite_key\":") + JsonQuote(key) +
                ",\"user_id\":" + JsonQuote(senderStr) +
                ",\"username\":" + JsonQuote(username) +
                ",\"display_name\":" + JsonQuote(displayName) +
                ",\"party_id\":" + JsonQuote(invite.PartyId()) +
                ",\"valid\":" + JsonBool(invite.IsValid()) + "}");
        }
    }

    void ApplyTokenAndConnect(
        std::string const& accessToken,
        std::string const& refreshToken,
        discordpp::AuthorizationTokenType tokenType,
        int64_t expiresAt,
        bool provisional,
        bool persistTokens)
    {
        if (!accessToken.empty()) {
            cachedAccessToken_ = accessToken;
        }
        if (!refreshToken.empty()) {
            cachedRefreshToken_ = refreshToken;
        }
        if (expiresAt > 0) {
            cachedExpiresAt_ = expiresAt;
        }
        cachedTokenType_ = tokenType;
        isProvisional_ = provisional;
        if (persistTokens && !provisional && (!cachedAccessToken_.empty() || !cachedRefreshToken_.empty())) {
            SavedAuthTokens toSave;
            toSave.accessToken = cachedAccessToken_;
            toSave.refreshToken = cachedRefreshToken_;
            toSave.tokenType = tokenType;
            toSave.expiresAt = cachedExpiresAt_;
            if (!cfg_.authFile.empty() && !SaveAuthTokens(cfg_.authFile, toSave)) {
                EmitLog("warning", kNotSavedText);
            }
        }

        if (cfg_.gamePid > 0) {
            client_->SetGameWindowPid(cfg_.gamePid);
        }

        EmitAuthState("connecting", false, provisional, currentUserId_, currentUsername_, currentDisplayName_, "Connecting...");
        client_->UpdateToken(tokenType, accessToken, [this](discordpp::ClientResult const& res) {
            if (!res.Successful()) {
                authInFlight_ = false;
                if (res.Type() == discordpp::ErrorType::HTTPError && static_cast<int>(res.Status()) == 401 &&
                    !cachedRefreshToken_.empty()) {
                    cachedAccessToken_.clear();
                    cachedExpiresAt_ = 0;
                    StartTokenRefresh(cachedRefreshToken_, false, false);
                    return;
                }
                std::string err = FormatResultError(res);
                EmitAuthError("update_token", err, res.ErrorCode(), static_cast<int32_t>(res.Status()));
                EmitAuthState("error", false, false, 0, "", "", err);
                return;
            }
            client_->Connect();
        });
    }

    void RestoreSavedAccessToken(SavedAuthTokens const& saved)
    {
        if (cfg_.appId == 0 || saved.accessToken.empty()) return;
        authInFlight_ = true;
        EmitAuthState("connecting", false, false, currentUserId_, currentUsername_, currentDisplayName_, "Restoring Discord login...");
        client_->FetchCurrentUser(
            saved.tokenType,
            saved.accessToken,
            [this, saved](discordpp::ClientResult const& res, uint64_t userId, std::string userName) {
                if (res.Successful()) {
                    if (userId != 0) {
                        currentUserId_ = userId;
                    }
                    if (!userName.empty() && currentUsername_.empty()) {
                        currentUsername_ = userName;
                        if (currentDisplayName_.empty()) {
                            currentDisplayName_ = userName;
                        }
                    }
                    ApplyTokenAndConnect(
                        saved.accessToken,
                        saved.refreshToken,
                        saved.tokenType,
                        saved.expiresAt,
                        false,
                        false);
                    return;
                }

                if (res.Type() == discordpp::ErrorType::HTTPError &&
                    static_cast<int>(res.Status()) == 401) {
                    cachedAccessToken_.clear();
                    cachedExpiresAt_ = 0;
                    if (!saved.refreshToken.empty()) {
                        StartTokenRefresh(saved.refreshToken, false, false);
                    } else {
                        authInFlight_ = false;
                        ClearAuthTokens(cfg_.authFile);
                        EmitAuthState("disconnected", false, false, 0, "", "", "Saved Discord session expired; reconnect in Options");
                    }
                    return;
                }

                // Transient network or server error: do not discard saved tokens, attempt direct connect.
                ApplyTokenAndConnect(
                    saved.accessToken,
                    saved.refreshToken,
                    saved.tokenType,
                    saved.expiresAt,
                    false,
                    false);
            });
    }

    void StartTokenRefresh(
        std::string const& refreshToken,
        bool silentExpirationRefresh,
        bool fallbackToCachedAccess = false)
    {
        if (cfg_.appId == 0 || refreshToken.empty() || refreshToken != cachedRefreshToken_) return;
        authInFlight_ = true;
        if (!silentExpirationRefresh) {
            EmitAuthState("refreshing", false, false, currentUserId_, currentUsername_, currentDisplayName_, "Refreshing Discord login...");
        }
        client_->RefreshToken(
            cfg_.appId,
            refreshToken,
            [this, refreshToken, silentExpirationRefresh, fallbackToCachedAccess](
                discordpp::ClientResult const& res,
                std::string accessToken,
                std::string newRefreshToken,
                discordpp::AuthorizationTokenType tokenType,
                int32_t expiresIn,
                std::string) {
                // The player disconnected, or a newer sign-in took this one's place.
                if (refreshToken != cachedRefreshToken_) return;
                if (!res.Successful()) {
                    std::string err = FormatResultError(res);
                    bool const accessStillValid = !cachedAccessToken_.empty() &&
                        (cachedExpiresAt_ == 0 || NowEpochSeconds() + 120 < cachedExpiresAt_);
                    if (fallbackToCachedAccess && accessStillValid) {
                        EmitLog("warning", "Discord token refresh failed (" + err + "); the saved access token stays in use until it expires.");
                        if (!sdkReady_) {
                            ApplyTokenAndConnect(
                                cachedAccessToken_,
                                cachedRefreshToken_,
                                cachedTokenType_,
                                cachedExpiresAt_,
                                false,
                                false);
                        }
                        return;
                    }

                    authInFlight_ = false;
                    // Only a refresh token Discord no longer accepts is forgotten. Any other answer
                    // (invalid_client is an application setting; network errors pass) keeps the saved
                    // tokens, so the next start tries again instead of asking the player to sign in.
                    std::string body = res.ResponseBody();
                    bool const invalidGrant = ContainsAsciiInsensitive(body, "invalid_grant") ||
                        ContainsAsciiInsensitive(err, "invalid_grant");
                    if (invalidGrant) {
                        cachedAccessToken_.clear();
                        cachedRefreshToken_.clear();
                        cachedExpiresAt_ = 0;
                        ClearAuthTokens(cfg_.authFile);
                        EmitLog("warning", "Discord no longer accepts the saved session; sign in again in Options.");
                    } else {
                        EmitLog("warning", "Discord token refresh failed; the saved session is kept for the next start.");
                    }
                    if (!silentExpirationRefresh) {
                        EmitAuthError("refresh_token", err, res.ErrorCode(), static_cast<int32_t>(res.Status()));
                    } else {
                        EmitAuthError("token_expired", err, res.ErrorCode(), static_cast<int32_t>(res.Status()));
                    }
                    EmitAuthState("disconnected", false, false, 0, "", "", "Saved session expired; reconnect in Options");
                    return;
                }
                int64_t const expiresAt = (expiresIn > 0) ? (NowEpochSeconds() + expiresIn) : (NowEpochSeconds() + 604800);
                std::string const effectiveRefresh = newRefreshToken.empty() ? refreshToken : newRefreshToken;
                ApplyTokenAndConnect(accessToken, effectiveRefresh, tokenType, expiresAt, false, true);
            });
    }

    void StopBrowserAuth()
    {
        browserAuthCancel_.store(true);
        if (browserAuthThread_.joinable()) {
            browserAuthThread_.join();
        }
        browserAuthCancel_.store(false);
        browserAuthReady_.store(false);
        std::lock_guard<std::mutex> lock(browserAuthMutex_);
        browserAuthOutcome_ = BrowserAuthOutcome{};
    }

    void ExchangeAuthCode(std::string const& code, std::string const& redirectUri, std::string const& verifierStr)
    {
        EmitAuthState("authorizing", false, false, 0, "", "", "Exchanging authorization code...");
        client_->GetToken(
            cfg_.appId,
            code,
            verifierStr,
            redirectUri,
            [this](
                discordpp::ClientResult const& tokenRes,
                std::string accessToken,
                std::string refreshToken,
                discordpp::AuthorizationTokenType tokenType,
                int32_t expiresIn,
                std::string) {
                if (!tokenRes.Successful()) {
                    authInFlight_ = false;
                    std::string err = FormatResultError(tokenRes);
                    EmitAuthError("get_token", err, tokenRes.ErrorCode(), static_cast<int32_t>(tokenRes.Status()));
                    EmitAuthState("error", false, false, 0, "", "", err);
                    return;
                }
                int64_t const expiresAt = (expiresIn > 0) ? (NowEpochSeconds() + expiresIn) : (NowEpochSeconds() + 604800);
                ApplyTokenAndConnect(accessToken, refreshToken, tokenType, expiresAt, false, true);
            });
    }

    bool StartBrowserLoopbackAuth(
        std::string const& verifierStr,
        std::string const& challengeStr,
        std::string const& scopes)
    {
        StopBrowserAuth();

        WSADATA wsaData{};
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
            return false;
        }

        SOCKET listenSock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock == INVALID_SOCKET) {
            WSACleanup();
            return false;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0; // Ephemeral RFC 8252 loopback port matching http://127.0.0.1/callback.

        if (::bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
            ::listen(listenSock, 4) == SOCKET_ERROR) {
            ::closesocket(listenSock);
            WSACleanup();
            return false;
        }

        int addrLen = sizeof(addr);
        if (::getsockname(listenSock, reinterpret_cast<sockaddr*>(&addr), &addrLen) == SOCKET_ERROR) {
            ::closesocket(listenSock);
            WSACleanup();
            return false;
        }

        uint16_t const port = ntohs(addr.sin_port);
        std::string const redirectUri = "http://127.0.0.1:" + std::to_string(port) + "/callback";
        std::string const state = GenerateRandomHex(16);

        std::string const authUrl =
            "https://discord.com/oauth2/authorize?client_id=" + std::to_string(cfg_.appId) +
            "&response_type=code" +
            "&redirect_uri=" + UrlEncode(redirectUri) +
            "&scope=" + UrlEncode(scopes) +
            "&code_challenge=" + UrlEncode(challengeStr) +
            "&code_challenge_method=S256" +
            "&state=" + UrlEncode(state);

        EmitLog("info", "Discord IPC Authorize rejected omitted redirect_uri; falling back to browser loopback OAuth2 on " + redirectUri);
        EmitAuthState("authorizing", false, false, 0, "", "", "Complete Discord sign-in in your browser...");

        HINSTANCE const launched = ShellExecuteA(nullptr, "open", authUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<intptr_t>(launched) <= 32) {
            ::closesocket(listenSock);
            WSACleanup();
            return false;
        }

        browserAuthCancel_.store(false);
        browserAuthReady_.store(false);
        browserAuthThread_ = std::thread([this, listenSock, redirectUri, verifierStr, state]() {
            BrowserAuthOutcome outcome;
            outcome.redirectUri = redirectUri;
            outcome.verifier = verifierStr;

            auto sendHtml = [](SOCKET clientSock, char const* statusLine, char const* title, char const* bodyText) {
                std::string html =
                    "<!doctype html><html><head><meta charset=\"utf-8\"><title>" + std::string(title) +
                    "</title><style>body{background:#0b0e12;color:#eceef0;font-family:Segoe UI,Arial,sans-serif;"
                    "display:flex;align-items:center;justify-content:center;min-height:100vh;margin:0;}"
                    ".card{background:#14181f;border:1px solid #2b313a;padding:28px 34px;max-width:460px;}"
                    "h1{font-size:18px;margin:0 0 10px;color:#e8a33d;letter-spacing:.04em;}"
                    "p{font-size:14px;line-height:1.5;color:#c4cad1;margin:0;}</style></head><body>"
                    "<div class=\"card\"><h1>" + std::string(title) + "</h1><p>" + std::string(bodyText) +
                    "</p></div></body></html>";
                std::string resp =
                    "HTTP/1.1 " + std::string(statusLine) + "\r\n"
                    "Content-Type: text/html; charset=utf-8\r\n"
                    "Content-Length: " + std::to_string(html.size()) + "\r\n"
                    "Connection: close\r\n\r\n" + html;
                ::send(clientSock, resp.data(), static_cast<int>(resp.size()), 0);
            };

            auto const deadline = SteadyClock::now() + std::chrono::seconds(180);
            while (!browserAuthCancel_.load() && !stopRequested_.load() && SteadyClock::now() < deadline) {
                fd_set readSet;
                FD_ZERO(&readSet);
                FD_SET(listenSock, &readSet);
                timeval tv{};
                tv.tv_sec = 0;
                tv.tv_usec = 100000; // 100 ms poll for prompt cancel/shutdown.
                int const sel = ::select(0, &readSet, nullptr, nullptr, &tv);
                if (sel <= 0) {
                    if (sel == SOCKET_ERROR) {
                        outcome.error = "Local OAuth2 callback listener failed.";
                        break;
                    }
                    continue;
                }

                SOCKET clientSock = ::accept(listenSock, nullptr, nullptr);
                if (clientSock == INVALID_SOCKET) {
                    continue;
                }

                DWORD recvTimeoutMs = 5000;
                ::setsockopt(clientSock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char const*>(&recvTimeoutMs), sizeof(recvTimeoutMs));

                std::string request;
                char buf[2048];
                while (request.size() < 8192) {
                    int const n = ::recv(clientSock, buf, sizeof(buf), 0);
                    if (n <= 0) break;
                    request.append(buf, static_cast<size_t>(n));
                    if (request.find("\r\n\r\n") != std::string::npos) break;
                }

                size_t const lineEnd = request.find("\r\n");
                std::string const reqLine = (lineEnd != std::string::npos) ? request.substr(0, lineEnd) : request;
                std::string target;
                size_t const sp1 = reqLine.find(' ');
                if (sp1 != std::string::npos) {
                    size_t const sp2 = reqLine.find(' ', sp1 + 1);
                    if (sp2 != std::string::npos) {
                        target = reqLine.substr(sp1 + 1, sp2 - sp1 - 1);
                    }
                }

                size_t const qPos = target.find('?');
                std::string const path = (qPos == std::string::npos) ? target : target.substr(0, qPos);
                if (path != "/callback") {
                    char const* notFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                    ::send(clientSock, notFound, static_cast<int>(std::strlen(notFound)), 0);
                    ::closesocket(clientSock);
                    continue;
                }

                std::string const query = (qPos == std::string::npos) ? std::string{} : target.substr(qPos + 1);
                std::unordered_map<std::string, std::string> params;
                size_t pos = 0;
                while (pos < query.size()) {
                    size_t amp = query.find('&', pos);
                    if (amp == std::string::npos) amp = query.size();
                    std::string_view part(query.data() + pos, amp - pos);
                    size_t eq = part.find('=');
                    if (eq != std::string_view::npos) {
                        params[UrlDecode(part.substr(0, eq))] = UrlDecode(part.substr(eq + 1));
                    }
                    pos = amp + 1;
                }

                auto itErr = params.find("error");
                if (itErr != params.end() && !itErr->second.empty()) {
                    std::string desc = params.count("error_description") ? params["error_description"] : "";
                    outcome.error = desc.empty() ? ("OAuth2 error: " + itErr->second) : (itErr->second + ": " + desc);
                    sendHtml(
                        clientSock,
                        "400 Bad Request",
                        "DISCORD SIGN-IN CANCELED",
                        "Authorization was not completed. You can close this tab and return to Tiberian Sun.");
                    ::closesocket(clientSock);
                    outcome.completed = true;
                    break;
                }

                std::string const gotState = params.count("state") ? params["state"] : "";
                std::string const gotCode = params.count("code") ? params["code"] : "";
                if (gotState != state || gotCode.empty()) {
                    outcome.error = "Invalid or mismatched OAuth2 callback state.";
                    sendHtml(
                        clientSock,
                        "400 Bad Request",
                        "DISCORD SIGN-IN FAILED",
                        "Invalid OAuth2 callback response. Close this tab and try connecting again in Options.");
                    ::closesocket(clientSock);
                    outcome.completed = true;
                    break;
                }

                outcome.code = gotCode;
                outcome.completed = true;
                sendHtml(
                    clientSock,
                    "200 OK",
                    "DISCORD CONNECTED",
                    "Authorization complete. You can close this browser tab and return to Tiberian Sun Definitive Edition.");
                ::closesocket(clientSock);
                break;
            }

            ::closesocket(listenSock);
            WSACleanup();

            if (!outcome.completed) {
                if (browserAuthCancel_.load() || stopRequested_.load()) {
                    outcome.canceled = true;
                } else if (outcome.error.empty()) {
                    outcome.error = "Browser sign-in timed out. Click Connect Discord to try again.";
                }
            }

            {
                std::lock_guard<std::mutex> lock(browserAuthMutex_);
                browserAuthOutcome_ = std::move(outcome);
            }
            browserAuthReady_.store(true);
        });
        return true;
    }

    void DrainBrowserAuth()
    {
        if (!browserAuthReady_.exchange(false)) return;
        if (browserAuthThread_.joinable()) {
            browserAuthThread_.join();
        }
        BrowserAuthOutcome outcome;
        {
            std::lock_guard<std::mutex> lock(browserAuthMutex_);
            outcome = std::move(browserAuthOutcome_);
            browserAuthOutcome_ = BrowserAuthOutcome{};
        }
        if (outcome.canceled || !authInFlight_) {
            return;
        }
        if (!outcome.code.empty()) {
            ExchangeAuthCode(outcome.code, outcome.redirectUri, outcome.verifier);
            return;
        }
        authInFlight_ = false;
        std::string err = outcome.error.empty() ? "Browser authorization canceled." : outcome.error;
        EmitAuthError("authorize", err, 0, 0);
        EmitAuthState("disconnected", false, false, 0, "", "", err);
    }

    void StartDeviceFlowAuth(std::string const& scopes)
    {
        discordpp::DeviceAuthorizationArgs devArgs;
        devArgs.SetClientId(cfg_.appId);
        devArgs.SetScopes(scopes);

        EmitLog("info", "Discord IPC Authorize rejected omitted redirect_uri; falling back to Discord device authorization flow.");
        EmitAuthState("authorizing", false, false, 0, "", "", "Complete Discord sign-in in Discord or your browser...");

        client_->GetTokenFromDevice(
            devArgs,
            [this](
                discordpp::ClientResult const& res,
                std::string accessToken,
                std::string refreshToken,
                discordpp::AuthorizationTokenType tokenType,
                int32_t expiresIn,
                std::string /*grantedScopes*/) {
                if (!res.Successful() || accessToken.empty()) {
                    authInFlight_ = false;
                    std::string err = res.Successful()
                        ? "Discord sign-in canceled or returned an empty token."
                        : FormatResultError(res);
                    EmitAuthError("authorize_device", err, res.ErrorCode(), static_cast<int32_t>(res.Status()));
                    EmitAuthState("disconnected", false, false, 0, "", "", err);
                    return;
                }
                int64_t const expiresAt = (expiresIn > 0) ? (NowEpochSeconds() + expiresIn) : (NowEpochSeconds() + 604800);
                ApplyTokenAndConnect(accessToken, refreshToken, tokenType, expiresAt, false, true);
            });
    }

    void HandleAuthConnect()
    {
        if (cfg_.appId == 0) {
            EmitAuthError("auth_connect", "Missing Discord Application ID");
            return;
        }
        if (authInFlight_) return;
        authInFlight_ = true;
        EmitAuthState("authorizing", false, false, 0, "", "", "Opening Discord authorization...");

        auto verifier = client_->CreateAuthorizationCodeVerifier();
        std::string verifierStr = verifier.Verifier();
        auto challengeObj = verifier.Challenge();
        std::string scopes = discordpp::Client::GetDefaultCommunicationScopes();

        discordpp::AuthorizationArgs args;
        args.SetClientId(cfg_.appId);
        args.SetScopes(scopes);
        args.SetCodeChallenge(challengeObj);

        client_->Authorize(
            args,
            [this, verifierStr](
                discordpp::ClientResult const& res,
                std::string code,
                std::string redirectUri) {
                if (!res.Successful() || code.empty()) {
                    authInFlight_ = false;
                    std::string err = res.Successful() ? "Authorization canceled or empty code." : FormatResultError(res);
                    if (!res.Successful() && ShouldFallbackToBrowserOAuth(res, err)) {
                        EmitLog("error", "Discord IPC Authorize failed (" + err + "). Set ONLY http://127.0.0.1/callback under Developer Portal -> OAuth2 -> Redirects (Public Client ON).");
                        err = "OAuth2 portal setup: keep ONLY http://127.0.0.1/callback in Developer Portal -> OAuth2 -> Redirects";
                    }
                    EmitAuthError("authorize", err, res.ErrorCode(), static_cast<int32_t>(res.Status()));
                    EmitAuthState("error", false, false, 0, "", "", err);
                    return;
                }
                ExchangeAuthCode(code, redirectUri, verifierStr);
            });
    }

    void HandleAuthProvisional(JsonValue const& cmd)
    {
        if (cfg_.appId == 0) {
            EmitAuthError("auth_provisional", "Missing Discord Application ID");
            return;
        }
        int64_t providerInt = cmd.GetInt("external_auth_type", 0);
        auto provider = static_cast<discordpp::AuthenticationExternalAuthType>(providerInt);
        std::string extToken = cmd.GetString("external_auth_token");
        if (extToken.empty()) {
            std::string err = "Provisional Discord auth requires an external identity token; configure OAuth2 in Discord instead.";
            EmitAuthError("provisional", err);
            EmitAuthState("disconnected", false, false, 0, "", "", err);
            return;
        }

        authInFlight_ = true;
        EmitAuthState("authorizing", false, true, 0, "", "", "Requesting provisional account...");
        client_->GetProvisionalToken(
            cfg_.appId,
            provider,
            extToken,
            [this](
                discordpp::ClientResult const& res,
                std::string accessToken,
                std::string refreshToken,
                discordpp::AuthorizationTokenType tokenType,
                int32_t expiresIn,
                std::string) {
                if (!res.Successful()) {
                    authInFlight_ = false;
                    std::string err = FormatResultError(res);
                    EmitAuthError("provisional", err, res.ErrorCode(), static_cast<int32_t>(res.Status()));
                    EmitAuthState("error", false, false, 0, "", "", err);
                    return;
                }
                int64_t const expiresAt = (expiresIn > 0) ? (NowEpochSeconds() + expiresIn) : (NowEpochSeconds() + 3600);
                ApplyTokenAndConnect(accessToken, refreshToken, tokenType, expiresAt, true, false);
            });
    }

    void HandleAuthDisconnect()
    {
        StopBrowserAuth();
        if (client_) {
            client_->AbortAuthorize();
        }
        authInFlight_ = false;
        sdkReady_ = false;
        isProvisional_ = false;
        currentUserId_ = 0;
        currentUsername_.clear();
        currentDisplayName_.clear();
        cachedAccessToken_.clear();
        cachedRefreshToken_.clear();
        cachedExpiresAt_ = 0;
        ClearAuthTokens(cfg_.authFile);

        if (mmActive_ && mmLobbyId_ != 0) {
            client_->LeaveLobby(mmLobbyId_, [](discordpp::ClientResult const&) {});
            mmLobbyId_ = 0;
            mmActive_ = false;
        }
        activeRoomSecret_.clear();
        roomSyncPending_ = false;
        roomJoinInFlight_ = false;
        if (roomLobbyId_ != 0) {
            client_->LeaveLobby(roomLobbyId_, [](discordpp::ClientResult const&) {});
            roomLobbyId_ = 0;
        }
        ResetInviteSession();
        cachedPresence_.partyId.clear();
        cachedPresence_.joinSecret.clear();
        client_->Disconnect();
        EmitAuthState("disconnected", false, false, 0, "", "", "Disconnected");
    }

    static std::string FitActivityText(std::string text)
    {
        if (!text.empty() && text.size() < 2) {
            text.push_back(' ');
        }
        return text;
    }

    void InvalidateParty()
    {
        ++partyGeneration_;
        partyPublished_ = false;
        queuedOutgoingInvites_.clear();
        std::erase_if(pendingInvites_, [](auto const& entry) {
            return entry.second.Type() == discordpp::ActivityActionTypes::JoinRequest;
        });
    }

    void ResetInviteSession()
    {
        ++connectionGeneration_;
        InvalidateParty();
        pendingInvites_.clear();
        presenceInFlight_ = false;
        presenceResubmitQueued_ = false;
    }

    void SubmitCachedPresence()
    {
        // Only publish through Social SDK when authenticated/connected to Discord's gateway.
        // Local desktop Discord IPC presence (and overlay attachment) is owned directly by Game.exe
        // so Desktop Discord binds the in-game overlay to Game.exe's window PID rather than this
        // headless bridge process.
        if (!cachedPresence_.active || !sdkReady_) return;
        if (presenceInFlight_) {
            presenceResubmitQueued_ = true;
            return;
        }

        discordpp::Activity activity;
        activity.SetType(discordpp::ActivityTypes::Playing);
        activity.SetSupportedPlatforms(discordpp::ActivityGamePlatforms::Desktop);
        if (!cachedPresence_.details.empty()) activity.SetDetails(FitActivityText(cachedPresence_.details));
        if (!cachedPresence_.state.empty()) activity.SetState(FitActivityText(cachedPresence_.state));

        if (cachedPresence_.startTs > 0) {
            discordpp::ActivityTimestamps ts;
            ts.SetStart(cachedPresence_.startTs);
            activity.SetTimestamps(ts);
        }

        if (!cachedPresence_.partyId.empty() && cachedPresence_.partyMax > 0) {
            discordpp::ActivityParty party;
            party.SetId(cachedPresence_.partyId);
            party.SetCurrentSize(std::max<int32_t>(1, cachedPresence_.partySize));
            party.SetMaxSize(std::max<int32_t>(1, cachedPresence_.partyMax));
            party.SetPrivacy(discordpp::ActivityPartyPrivacy::Private);
            activity.SetParty(party);
        }

        if (!cachedPresence_.joinSecret.empty()) {
            discordpp::ActivitySecrets secrets;
            secrets.SetJoin(cachedPresence_.joinSecret);
            activity.SetSecrets(secrets);
        }

        bool const sendImages = !disableImageAssets_ &&
            (!cachedPresence_.largeImage.empty() || !cachedPresence_.smallImage.empty());
        if (sendImages) {
            discordpp::ActivityAssets assets;
            if (!cachedPresence_.largeImage.empty()) assets.SetLargeImage(cachedPresence_.largeImage);
            if (!cachedPresence_.largeText.empty() && !cachedPresence_.largeImage.empty()) {
                assets.SetLargeText(FitActivityText(cachedPresence_.largeText));
            }
            if (!cachedPresence_.smallImage.empty()) assets.SetSmallImage(cachedPresence_.smallImage);
            if (!cachedPresence_.smallText.empty() && !cachedPresence_.smallImage.empty()) {
                assets.SetSmallText(FitActivityText(cachedPresence_.smallText));
            }
            activity.SetAssets(assets);
        }

        presenceInFlight_ = true;
        client_->UpdateRichPresence(activity, [this, sendImages, session = connectionGeneration_, party = partyGeneration_](discordpp::ClientResult const& res) {
            if (session != connectionGeneration_) return;
            presenceInFlight_ = false;
            if (!cachedPresence_.active) {
                client_->ClearRichPresence();
                return;
            }
            if (party != partyGeneration_ || presenceResubmitQueued_) {
                presenceResubmitQueued_ = false;
                SubmitCachedPresence();
                return;
            }
            partyPublished_ = res.Successful() && !cachedPresence_.joinSecret.empty();
            if (!res.Successful()) {
                std::string err = res.Error();
                std::string fullErr = err.empty() ? res.ToString() : err;
                if (sendImages && !disableImageAssets_ &&
                    (ContainsAsciiInsensitive(fullErr, "Unable to resolve") ||
                     ContainsAsciiInsensitive(fullErr, "image") ||
                     ContainsAsciiInsensitive(fullErr, "asset"))) {
                    disableImageAssets_ = true;
                    EmitLog("info", "Discord Rich Presence image asset unavailable for app; retrying without image assets.");
                    SubmitCachedPresence();
                    return;
                }
                EmitLog("warning", std::string("UpdateRichPresence failed: ") + ErrorTypeName(res.Type()));
            }

            if (!queuedOutgoingInvites_.empty()) {
                std::vector<PendingOutgoingInvite> ready;
                ready.swap(queuedOutgoingInvites_);
                for (auto& inv : ready) {
                    DispatchOutgoingInvite(std::move(inv));
                }
            }
        });
    }

    void InviteResult(uint64_t userId, std::string const& error)
    {
        EmitLine(
            std::string("{\"type\":\"invite_result\",\"user_id\":") +
            JsonQuote(std::to_string(userId)) + ",\"ok\":" + JsonBool(error.empty()) +
            ",\"error\":" + JsonQuote(error) + "}");
    }

    void DispatchOutgoingInvite(PendingOutgoingInvite inv)
    {
        if (inv.userId == 0) return;
        if (!sdkReady_) {
            return InviteResult(inv.userId, "Connect your Discord account first.");
        }
        if (inv.generation != partyGeneration_ || inv.partyId != cachedPresence_.partyId ||
            !cachedPresence_.active || cachedPresence_.joinSecret.empty()) {
            return InviteResult(inv.userId, "This private invitation is no longer active.");
        }
        if (presenceInFlight_) {
            if (queuedOutgoingInvites_.size() >= 16) return InviteResult(inv.userId, "Wait for Discord to finish updating.");
            queuedOutgoingInvites_.push_back(std::move(inv));
            return;
        }
        if (!partyPublished_) return InviteResult(inv.userId, "Discord could not publish the private invitation.");
        client_->SendActivityInvite(
            inv.userId,
            inv.content,
            [this, inv](discordpp::ClientResult const& res) {
                if (inv.generation != partyGeneration_) return;
                if (!res.Successful() && !inv.retriedAfterMissing && queuedOutgoingInvites_.size() < 16) {
                    std::string errText = res.Error() + " " + res.ToString();
                    if (ContainsAsciiInsensitive(errText, "Activity Missing")) {
                        PendingOutgoingInvite retry = inv;
                        retry.retriedAfterMissing = true;
                        partyPublished_ = false;
                        queuedOutgoingInvites_.push_back(std::move(retry));
                        if (!presenceInFlight_) SubmitCachedPresence();
                        return;
                    }
                }
                InviteResult(inv.userId, res.Successful() ? "" : "Discord could not send the invitation.");
            });
    }

    void EmitRelationships()
    {
        struct FriendRow {
            int rank = 3;
            std::string id;
            std::string username;
            std::string displayName;
            std::string status;
            bool playingSameGame = false;
            std::string partyId;
            int32_t partySize = 0;
            int32_t partyMax = 0;
        };

        std::vector<FriendRow> rows;
        auto rels = client_->GetRelationships();
        rows.reserve(rels.size());
        for (auto const& rel : rels) {
            bool isFriend =
                rel.DiscordRelationshipType() == discordpp::RelationshipType::Friend ||
                rel.GameRelationshipType() == discordpp::RelationshipType::Friend;
            if (!isFriend) continue;

            FriendRow row;
            row.id = std::to_string(rel.Id());
            row.status = "offline";
            if (auto u = rel.User(); u.has_value()) {
                row.username = u->Username();
                row.displayName = u->DisplayName();
                row.status = UserStatusName(u->Status());
                if (auto act = u->GameActivity(); act.has_value()) {
                    row.playingSameGame = true;
                    if (auto party = act->Party(); party.has_value()) {
                        row.partyId = party->Id();
                        row.partySize = party->CurrentSize();
                        row.partyMax = party->MaxSize();
                    }
                }
            }
            if (row.displayName.empty()) {
                row.displayName = row.username.empty() ? row.id : row.username;
            }
            if (row.playingSameGame) {
                row.rank = 0;
            } else if (row.status != "offline" && row.status != "invisible" && row.status != "unknown") {
                row.rank = 1;
            } else {
                row.rank = 2;
            }
            rows.push_back(std::move(row));
        }

        std::sort(rows.begin(), rows.end(), [](FriendRow const& a, FriendRow const& b) {
            if (a.rank != b.rank) return a.rank < b.rank;
            return _stricmp(a.displayName.c_str(), b.displayName.c_str()) < 0;
        });

        std::ostringstream oss;
        oss << "{\"type\":\"relationships\",\"friends\":[";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i > 0) oss << ',';
            auto const& r = rows[i];
            oss << "{\"user_id\":" << JsonQuote(r.id)
                << ",\"username\":" << JsonQuote(r.username)
                << ",\"display_name\":" << JsonQuote(r.displayName)
                << ",\"status\":" << JsonQuote(r.status)
                << ",\"in_game\":" << JsonBool(r.playingSameGame)
                << ",\"party_id\":" << JsonQuote(r.partyId)
                << ",\"party_size\":" << r.partySize
                << ",\"party_max\":" << r.partyMax << "}";
        }
        oss << "]}";
        EmitLine(oss.str());
    }

    // -------------------------------------------------------------------------
    // Matchmaking (`TSMM1-<build>-<rules>`)
    // -------------------------------------------------------------------------

    void HandleMatchmakeStart(JsonValue const& cmd)
    {
        if (!sdkReady_) {
            EmitLine("{\"type\":\"match_error\",\"message\":\"Connect Discord account in Options -> Online to use Discord Matchmaking.\"}");
            return;
        }
        std::string secret = cmd.GetString("secret");
        if (secret.empty()) {
            EmitLine("{\"type\":\"match_error\",\"message\":\"Missing matchmaking secret.\"}");
            return;
        }

        if (mmLobbyId_ != 0 && mmSecret_ != secret) {
            uint64_t oldId = mmLobbyId_;
            mmLobbyId_ = 0;
            client_->LeaveLobby(oldId, [](discordpp::ClientResult const&) {});
        }

        mmActive_ = true;
        mmSecret_ = secret;
        mmHostRequested_ = false;
        mmHostPublished_ = false;
        mmMatchEmitted_ = false;
        int64_t waitMs = cmd.GetInt("host_wait_ms", 4500);
        mmHostWaitMs_ = static_cast<uint32_t>(std::clamp<int64_t>(waitMs, 500, 30000));
        mmMemberMeta_ = cmd.GetStringMap("member_meta");
        mmStartTime_ = SteadyClock::now();

        EmitLine(
            std::string("{\"type\":\"match_state\",\"state\":\"searching\",\"secret\":") +
            JsonQuote(mmSecret_) + "}");
        JoinMatchLobby();
    }

    void JoinMatchLobby()
    {
        if (!mmActive_ || !sdkReady_ || mmSecret_.empty() || mmJoinPending_) return;
        mmJoinPending_ = true;
        std::string secretCopy = mmSecret_;
        client_->CreateOrJoinLobby(
            secretCopy,
            [this, secretCopy](discordpp::ClientResult const& res, uint64_t lobbyId) {
                mmJoinPending_ = false;
                if (!mmActive_ || mmSecret_ != secretCopy) {
                    if (res.Successful() && lobbyId != 0) {
                        client_->LeaveLobby(lobbyId, [](discordpp::ClientResult const&) {});
                    }
                    return;
                }
                if (!res.Successful() || lobbyId == 0) {
                    std::string err = FormatResultError(res);
                    EmitLine(
                        std::string("{\"type\":\"match_error\",\"message\":") + JsonQuote(err) + "}");
                    return;
                }
                mmLobbyId_ = lobbyId;
                InspectMatchLobby();
            });
    }

    void InspectMatchLobby()
    {
        if (!mmActive_ || mmLobbyId_ == 0 || !sdkReady_) return;
        auto lobby = client_->GetLobbyHandle(mmLobbyId_);
        if (!lobby.has_value()) return;

        auto meta = lobby->Metadata();
        auto secretIt = meta.find("host_join_secret");
        auto hostIdIt = meta.find("host_user_id");
        std::string hostJoinSecret = (secretIt != meta.end()) ? secretIt->second : std::string{};
        std::string hostUserId = (hostIdIt != meta.end()) ? hostIdIt->second : std::string{};
        std::string hostName = meta.count("host_name") ? meta["host_name"] : std::string{};

        uint64_t myId = currentUserId_;
        std::string myIdStr = myId ? std::to_string(myId) : std::string{};

        if (!hostJoinSecret.empty() && hostUserId != myIdStr) {
            if (!mmMatchEmitted_) {
                mmMatchEmitted_ = true;
                EmitLine(
                    std::string("{\"type\":\"match_found\",\"lobby_id\":") +
                    JsonQuote(std::to_string(mmLobbyId_)) +
                    ",\"bucket\":" + JsonQuote(mmSecret_) +
                    ",\"secret\":" + JsonQuote(hostJoinSecret) +
                    ",\"host_user_id\":" + JsonQuote(hostUserId) +
                    ",\"host_name\":" + JsonQuote(hostName) + "}");
            }
            return;
        }

        // Elect deterministic host = lowest connected userId (fall back to all members if connected flags lag).
        auto members = lobby->LobbyMembers();
        uint64_t lowestConnected = 0;
        size_t connectedCount = 0;
        for (auto const& m : members) {
            if (m.Connected()) {
                ++connectedCount;
                if (lowestConnected == 0 || m.Id() < lowestConnected) {
                    lowestConnected = m.Id();
                }
            }
        }
        if (connectedCount == 0) {
            for (auto const& m : members) {
                if (m.Id() != 0 && (lowestConnected == 0 || m.Id() < lowestConnected)) {
                    lowestConnected = m.Id();
                }
            }
            connectedCount = members.size();
        }
        if (lowestConnected == 0 && myId != 0) {
            lowestConnected = myId;
            connectedCount = std::max<size_t>(1, connectedCount);
        }

        if (!mmHostRequested_ && myId != 0 && lowestConnected == myId) {
            auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                SteadyClock::now() - mmStartTime_).count();
            if (connectedCount >= 2 || elapsedMs >= static_cast<long long>(mmHostWaitMs_)) {
                mmHostRequested_ = true;
                EmitLine(
                    std::string("{\"type\":\"match_host_needed\",\"lobby_id\":") +
                    JsonQuote(std::to_string(mmLobbyId_)) +
                    ",\"bucket\":" + JsonQuote(mmSecret_) +
                    ",\"members\":" + std::to_string(connectedCount) + "}");
            }
        }
    }

    void HandleMatchmakePublish(JsonValue const& cmd)
    {
        if (!mmActive_ || !sdkReady_ || mmSecret_.empty()) return;
        std::string hostJoinSecret = cmd.GetString("host_join_secret");
        if (hostJoinSecret.empty()) return;

        std::unordered_map<std::string, std::string> lobbyMeta;
        lobbyMeta["host_join_secret"] = hostJoinSecret;
        lobbyMeta["host_user_id"] = std::to_string(currentUserId_);
        std::string hostName = cmd.GetString("host_name");
        if (!hostName.empty()) lobbyMeta["host_name"] = hostName;
        std::string mapName = cmd.GetString("map");
        if (!mapName.empty()) lobbyMeta["map"] = mapName;

        std::unordered_map<std::string, std::string> memberMeta = mmMemberMeta_;
        memberMeta["role"] = "host";

        mmHostPublished_ = true;
        std::string secretCopy = mmSecret_;
        client_->CreateOrJoinLobbyWithMetadata(
            secretCopy,
            lobbyMeta,
            memberMeta,
            [this, secretCopy](discordpp::ClientResult const& res, uint64_t lobbyId) {
                if (!res.Successful()) {
                    EmitLog("warning", "matchmake_publish failed: " + FormatResultError(res));
                    return;
                }
                if (mmActive_ && mmSecret_ == secretCopy) {
                    mmLobbyId_ = lobbyId;
                    EmitLine(
                        std::string("{\"type\":\"match_published\",\"lobby_id\":") +
                        JsonQuote(std::to_string(lobbyId)) +
                        ",\"bucket\":" + JsonQuote(mmSecret_) + "}");
                }
            });
    }

    void HandleMatchmakeStop()
    {
        mmActive_ = false;
        mmSecret_.clear();
        mmHostRequested_ = false;
        mmHostPublished_ = false;
        mmMatchEmitted_ = false;
        mmJoinPending_ = false;
        if (mmLobbyId_ != 0) {
            uint64_t oldId = mmLobbyId_;
            mmLobbyId_ = 0;
            client_->LeaveLobby(oldId, [](discordpp::ClientResult const&) {});
        }
        EmitLine("{\"type\":\"match_state\",\"state\":\"idle\"}");
    }

    // -------------------------------------------------------------------------
    // Room Lobby Binding (`room_lobby_sync` / `room_lobby_leave`)
    // -------------------------------------------------------------------------

    void HandleRoomLobbySync(JsonValue const& cmd)
    {
        std::string secret = cmd.GetString("secret");
        if (secret.empty()) return;

        bool isHost = cmd.GetBool("is_host", false);
        auto lobbyMeta = cmd.GetStringMap("lobby_meta");
        auto memberMeta = cmd.GetStringMap("member_meta");

        // Avoid redundant PUT /api/v9/lobbies calls once already joined to this room secret.
        if (roomLobbyId_ != 0 && activeRoomSecret_ == secret && roomSecret_ == secret) {
            return;
        }

        if (!roomSecret_.empty() && roomSecret_ != secret) {
            activeRoomSecret_.clear();
            if (roomLobbyId_ != 0) {
                uint64_t oldId = roomLobbyId_;
                roomLobbyId_ = 0;
                client_->LeaveLobby(oldId, [](discordpp::ClientResult const&) {});
            }
        }

        roomSecret_ = secret;
        roomIsHost_ = isHost;
        lastRoomLobbyMeta_ = std::move(lobbyMeta);
        lastRoomMemberMeta_ = std::move(memberMeta);
        roomSyncPending_ = true;

        if (sdkReady_) {
            JoinOrSyncRoomLobby();
        }
    }

    void JoinOrSyncRoomLobby()
    {
        if (!roomSyncPending_ || roomSecret_.empty() || !sdkReady_ || roomJoinInFlight_) return;
        if (roomLobbyId_ != 0 && activeRoomSecret_ == roomSecret_) {
            roomSyncPending_ = false;
            return;
        }
        if (SteadyClock::now() < roomRetryNotBefore_) {
            return;
        }

        roomJoinInFlight_ = true;
        roomSyncPending_ = false;
        std::string secretCopy = roomSecret_;
        auto cb = [this, secretCopy](discordpp::ClientResult const& res, uint64_t lobbyId) {
            roomJoinInFlight_ = false;
            if (!res.Successful() || lobbyId == 0) {
                float retrySec = res.RetryAfter();
                int const httpStatus = static_cast<int>(res.Status());
                if (retrySec <= 0.0f) {
                    retrySec = (httpStatus == 429) ? 10.0f : 15.0f;
                }
                roomRetryNotBefore_ = SteadyClock::now() +
                    std::chrono::milliseconds(static_cast<int64_t>((retrySec + 0.5f) * 1000.0f));
                if (res.Retryable() || httpStatus == 429) {
                    roomSyncPending_ = true;
                }
                EmitLog("warning", "room_lobby_sync failed: " + FormatResultError(res));
                return;
            }
            if (roomSecret_ != secretCopy) {
                client_->LeaveLobby(lobbyId, [](discordpp::ClientResult const&) {});
                if (!roomSecret_.empty()) {
                    roomSyncPending_ = true;
                    JoinOrSyncRoomLobby();
                }
                return;
            }
            roomLobbyId_ = lobbyId;
            activeRoomSecret_ = secretCopy;
            EmitRoomLobbyState();
        };

        if (roomIsHost_) {
            client_->CreateOrJoinLobbyWithMetadata(secretCopy, lastRoomLobbyMeta_, lastRoomMemberMeta_, cb);
        } else {
            client_->CreateOrJoinLobby(secretCopy, cb);
        }
    }

    void EmitRoomLobbyState()
    {
        if (roomLobbyId_ == 0) return;
        auto lobby = client_->GetLobbyHandle(roomLobbyId_);
        if (!lobby.has_value()) return;

        auto meta = lobby->Metadata();
        auto members = lobby->LobbyMembers();

        std::ostringstream oss;
        oss << "{\"type\":\"room_lobby_state\",\"lobby_id\":" << JsonQuote(std::to_string(roomLobbyId_))
            << ",\"secret\":" << JsonQuote(roomSecret_)
            << ",\"member_count\":" << members.size()
            << ",\"metadata\":{";
        bool firstMeta = true;
        for (auto const& [k, v] : meta) {
            if (!firstMeta) oss << ',';
            firstMeta = false;
            oss << JsonQuote(k) << ':' << JsonQuote(v);
        }
        oss << "},\"members\":[";
        for (size_t i = 0; i < members.size(); ++i) {
            if (i > 0) oss << ',';
            auto const& m = members[i];
            std::string mName = std::to_string(m.Id());
            if (auto u = m.User(); u.has_value()) {
                mName = u->DisplayName();
            }
            oss << "{\"user_id\":" << JsonQuote(std::to_string(m.Id()))
                << ",\"name\":" << JsonQuote(mName)
                << ",\"connected\":" << JsonBool(m.Connected()) << "}";
        }
        oss << "]}";
        EmitLine(oss.str());
    }

    void HandleRoomLobbyLeave()
    {
        roomSecret_.clear();
        activeRoomSecret_.clear();
        roomIsHost_ = false;
        roomSyncPending_ = false;
        lastRoomLobbyMeta_.clear();
        lastRoomMemberMeta_.clear();
        if (roomLobbyId_ != 0) {
            uint64_t oldId = roomLobbyId_;
            roomLobbyId_ = 0;
            client_->LeaveLobby(oldId, [](discordpp::ClientResult const&) {});
        }
    }

    void DrainCommands()
    {
        std::vector<std::string> batch;
        {
            std::lock_guard<std::mutex> lock(inMutex_);
            if (inQueue_.empty()) return;
            batch.swap(inQueue_);
        }

        for (std::string const& line : batch) {
            JsonValue cmd;
            JsonParser parser(line);
            if (!parser.Parse(cmd) || cmd.type != JsonValue::Type::Object) {
                EmitLog("warning", "Malformed JSON command ignored");
                continue;
            }
            DispatchCommand(cmd);
            if (stopRequested_.load()) break;
        }
    }

    void DispatchCommand(JsonValue const& cmd)
    {
        std::string name = cmd.GetString("cmd");
        if (name == "shutdown" || name == "quit") {
            ResetInviteSession();
            stopRequested_.store(true);
            return;
        }
        if (name == "auth_connect") {
            HandleAuthConnect();
            return;
        }
        if (name == "auth_provisional") {
            HandleAuthProvisional(cmd);
            return;
        }
        if (name == "auth_disconnect") {
            HandleAuthDisconnect();
            return;
        }
        if (name == "presence") {
            cachedPresence_.active = true;
            cachedPresence_.details = cmd.GetString("details");
            cachedPresence_.state = cmd.GetString("state");
            cachedPresence_.startTs = cmd.GetUInt64("start_ts", 0);
            auto party = cmd.GetString("party_id");
            auto secret = cmd.GetString("join_secret");
            int const count = cmd.GetInt("party_size");
            int const seats = cmd.GetInt("party_max");
            bool const room = party.starts_with("tsc-");
            if (!IsInviteParty(party) || !IsInviteTicket(secret) || cmd.GetBool("party_public", true) ||
                room != secret.starts_with("TSJ2C-") || count < 1 || count >= seats || seats > (room ? 16 : 2)) {
                party.clear();
                secret.clear();
            }
            if (party != cachedPresence_.partyId || secret != cachedPresence_.joinSecret) {
                if (sdkReady_ && !cachedPresence_.joinSecret.empty()) client_->ClearRichPresence();
                InvalidateParty();
            }
            cachedPresence_.partyId = std::move(party);
            cachedPresence_.joinSecret = std::move(secret);
            cachedPresence_.partySize = cachedPresence_.partyId.empty() ? 0 : count;
            cachedPresence_.partyMax = cachedPresence_.partyId.empty() ? 0 : seats;
            cachedPresence_.largeImage = cmd.GetString("large_image");
            cachedPresence_.largeText = cmd.GetString("large_text");
            cachedPresence_.smallImage = cmd.GetString("small_image");
            cachedPresence_.smallText = cmd.GetString("small_text");
            SubmitCachedPresence();
            return;
        }
        if (name == "clear_presence") {
            InvalidateParty();
            cachedPresence_.active = false;
            cachedPresence_.joinSecret.clear();
            cachedPresence_.partyId.clear();
            presenceResubmitQueued_ = false;
            if (sdkReady_) {
                client_->ClearRichPresence();
            }
            return;
        }
        if (name == "reply_join") {
            std::string key = cmd.GetString("invite_key");
            bool allow = cmd.GetBool("allow", false);
            auto it = pendingInvites_.find(key);
            if (it == pendingInvites_.end()) return;
            discordpp::ActivityInvite invite = it->second;
            if (invite.Type() != discordpp::ActivityActionTypes::JoinRequest || !invite.IsValid() ||
                invite.SenderId() != cmd.GetUInt64("user_id") || invite.PartyId() != cachedPresence_.partyId ||
                !sdkReady_ || !partyPublished_) return;
            pendingInvites_.erase(it);
            if (allow) {
                client_->SendActivityJoinRequestReply(
                    invite,
                    [this](discordpp::ClientResult const& res) {
                        if (!res.Successful()) {
                            EmitLog("warning", "Discord could not accept the join request.");
                        }
                    });
            }
            return;
        }
        if (name == "send_invite") {
            PendingOutgoingInvite inv;
            inv.userId = cmd.GetUInt64("user_id", 0);
            inv.partyId = cmd.GetString("party_id");
            inv.generation = partyGeneration_;
            inv.content = cmd.GetString("content");
            DispatchOutgoingInvite(std::move(inv));
            return;
        }
        if (name == "accept_invite") {
            std::string key = cmd.GetString("invite_key");
            auto it = pendingInvites_.find(key);
            if (it == pendingInvites_.end()) return;
            discordpp::ActivityInvite invite = it->second;
            if (!sdkReady_ || invite.Type() != discordpp::ActivityActionTypes::Join || !invite.IsValid() ||
                invite.SenderId() != cmd.GetUInt64("user_id") || !IsInviteParty(invite.PartyId())) return;
            pendingInvites_.erase(it);
            client_->AcceptActivityInvite(
                invite,
                [this, session = connectionGeneration_, party = invite.PartyId()](discordpp::ClientResult const& res, std::string joinSecret) {
                    if (session != connectionGeneration_) return;
                    if (!res.Successful() || !IsInviteTicket(joinSecret) ||
                        party.starts_with("tsc-") != joinSecret.starts_with("TSJ2C-")) {
                        EmitLog("warning", "Discord could not open this private invitation.");
                        return;
                    }
                    EmitLine(
                        std::string("{\"type\":\"activity_join\",\"party_id\":") + JsonQuote(party) +
                        ",\"secret\":" + JsonQuote(joinSecret) + "}");
                });
            return;
        }
        if (name == "refresh_relationships") {
            if (sdkReady_) {
                EmitRelationships();
            }
            return;
        }
        if (name == "matchmake_start") {
            HandleMatchmakeStart(cmd);
            return;
        }
        if (name == "matchmake_publish") {
            HandleMatchmakePublish(cmd);
            return;
        }
        if (name == "matchmake_stop") {
            HandleMatchmakeStop();
            return;
        }
        if (name == "room_lobby_sync") {
            HandleRoomLobbySync(cmd);
            return;
        }
        if (name == "room_lobby_leave") {
            HandleRoomLobbyLeave();
            return;
        }
        if (name == "room_lobby_chat") {
            std::string content = cmd.GetString("content");
            if (roomLobbyId_ != 0 && !content.empty() && sdkReady_) {
                client_->SendLobbyMessage(
                    roomLobbyId_,
                    content,
                    [this](discordpp::ClientResult const& res, uint64_t) {
                        if (!res.Successful()) {
                            EmitLog("warning", "SendLobbyMessage failed: " + FormatResultError(res));
                        }
                    });
            }
            return;
        }
    }

    std::unordered_map<std::string, std::string> lastRoomLobbyMeta_;
    std::unordered_map<std::string, std::string> lastRoomMemberMeta_;
};

bool ParseArgs(int argc, char** argv, BridgeConfig& cfg)
{
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--self-test") {
            cfg.selfTest = true;
        } else if (arg == "--app-id" && i + 1 < argc) {
            try {
                cfg.appId = std::stoull(argv[++i]);
            } catch (...) {
                return false;
            }
        } else if (arg == "--game-pid" && i + 1 < argc) {
            try {
                cfg.gamePid = std::stoi(argv[++i]);
            } catch (...) {
                return false;
            }
        } else if (arg == "--game-exe" && i + 1 < argc) {
            cfg.gameExe = argv[++i];
        } else if (arg == "--launch-args" && i + 1 < argc) {
            cfg.launchArgs = argv[++i];
        } else if (arg == "--auth-file" && i + 1 < argc) {
            cfg.authFile = argv[++i];
        }
    }
    return true;
}

} // namespace

int wmain(int argc, wchar_t** wideArgv)
{
    // The arguments arrive as UTF-16; everything here works with UTF-8.
    std::vector<std::string> args(argc);
    std::vector<char*> argv(argc);
    for (int i = 0; i < argc; ++i) {
        int const size = WideCharToMultiByte(CP_UTF8, 0, wideArgv[i], -1, nullptr, 0, nullptr, nullptr);
        args[i].resize(size > 0 ? size : 1);
        WideCharToMultiByte(CP_UTF8, 0, wideArgv[i], -1, args[i].data(), size, nullptr, nullptr);
        argv[i] = args[i].data();
    }

    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);

    BridgeConfig cfg;
    if (!ParseArgs(argc, argv.data(), cfg)) {
        std::fprintf(stderr, "Invalid command-line arguments\n");
        return 2;
    }

    DiscordBridge bridge(cfg);
    if (cfg.selfTest) {
        return bridge.RunSelfTest();
    }
    if (cfg.appId == 0) {
        std::fprintf(stderr, "Missing --app-id (or pass --self-test)\n");
        return 2;
    }
    return bridge.RunLive();
}
