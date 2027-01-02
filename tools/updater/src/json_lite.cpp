#include "json_lite.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace tsde::updater::json {

namespace {

constexpr int kMaxDepth = 128;

class Parser {
public:
    explicit Parser(std::string_view src) : src_(src) {}

    bool ParseRoot(Value& out, std::string& err) {
        SkipWs();
        if (!ParseValue(out, 0, err)) return false;
        SkipWs();
        if (pos_ != src_.size()) {
            err = "Unexpected trailing characters after JSON value";
            return false;
        }
        return true;
    }

private:
    void SkipWs() {
        while (pos_ < src_.size()) {
            char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool Peek(char& c) const {
        if (pos_ >= src_.size()) return false;
        c = src_[pos_];
        return true;
    }

    bool Consume(char expected) {
        if (pos_ < src_.size() && src_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    static bool ParseHex4(std::string_view sv, uint32_t& out) {
        if (sv.size() != 4) return false;
        uint32_t val = 0;
        for (char c : sv) {
            val <<= 4;
            if (c >= '0' && c <= '9') val |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = val;
        return true;
    }

    static void AppendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool ParseString(std::string& out, std::string& err) {
        if (!Consume('"')) {
            err = "Expected '\"'";
            return false;
        }
        out.clear();
        while (pos_ < src_.size()) {
            unsigned char c = static_cast<unsigned char>(src_[pos_++]);
            if (c == '"') return true;
            if (c < 0x20) {
                err = "Unescaped control character in JSON string";
                return false;
            }
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (pos_ >= src_.size()) {
                err = "Unterminated escape sequence in JSON string";
                return false;
            }
            char esc = src_[pos_++];
            switch (esc) {
                case '"':  out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/'); break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    if (pos_ + 4 > src_.size()) {
                        err = "Truncated \\u escape in JSON string";
                        return false;
                    }
                    uint32_t cp = 0;
                    if (!ParseHex4(src_.substr(pos_, 4), cp)) {
                        err = "Invalid hex digits in \\u escape";
                        return false;
                    }
                    pos_ += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 6 <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                            uint32_t low = 0;
                            if (!ParseHex4(src_.substr(pos_ + 2, 4), low) || low < 0xDC00 || low > 0xDFFF) {
                                err = "Invalid UTF-16 low surrogate in JSON string";
                                return false;
                            }
                            pos_ += 6;
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                        } else {
                            err = "Unpaired UTF-16 high surrogate in JSON string";
                            return false;
                        }
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        err = "Unpaired UTF-16 low surrogate in JSON string";
                        return false;
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default:
                    err = "Invalid escape character in JSON string";
                    return false;
            }
        }
        err = "Unterminated JSON string";
        return false;
    }

    bool ParseNumber(Value& out, std::string& err) {
        const size_t start = pos_;
        bool negative = false;
        if (pos_ < src_.size() && src_[pos_] == '-') {
            negative = true;
            ++pos_;
        }
        if (pos_ >= src_.size()) {
            err = "Unexpected end of number";
            return false;
        }
        if (src_[pos_] == '0') {
            ++pos_;
            if (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                err = "Leading zeros not allowed in JSON numbers";
                return false;
            }
        } else if (src_[pos_] >= '1' && src_[pos_] <= '9') {
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        } else {
            err = "Invalid JSON number";
            return false;
        }

        bool is_float = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                err = "Expected digits after decimal point";
                return false;
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                err = "Expected digits in exponent";
                return false;
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }

        const std::string_view token = src_.substr(start, pos_ - start);
        if (!is_float) {
            if (negative) {
                int64_t iv = 0;
                auto res = std::from_chars(token.data(), token.data() + token.size(), iv);
                if (res.ec == std::errc{} && res.ptr == token.data() + token.size()) {
                    out = Value(iv);
                    return true;
                }
            } else {
                uint64_t uv = 0;
                auto res = std::from_chars(token.data(), token.data() + token.size(), uv);
                if (res.ec == std::errc{} && res.ptr == token.data() + token.size()) {
                    if (uv <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
                        out = Value(static_cast<int64_t>(uv));
                    } else {
                        out = Value(uv);
                    }
                    return true;
                }
            }
        }

        std::string tmp(token);
        char* endp = nullptr;
        double dv = std::strtod(tmp.c_str(), &endp);
        if (endp != tmp.c_str() + tmp.size() || !std::isfinite(dv)) {
            err = "Out-of-range JSON number";
            return false;
        }
        out = Value(dv);
        return true;
    }

    bool ParseArray(Value& out, int depth, std::string& err) {
        if (!Consume('[')) {
            err = "Expected '['";
            return false;
        }
        Value::Array arr;
        SkipWs();
        if (Consume(']')) {
            out = Value(std::move(arr));
            return true;
        }
        while (true) {
            SkipWs();
            Value elem;
            if (!ParseValue(elem, depth + 1, err)) return false;
            arr.push_back(std::move(elem));
            SkipWs();
            if (Consume(']')) {
                out = Value(std::move(arr));
                return true;
            }
            if (!Consume(',')) {
                err = "Expected ',' or ']' in JSON array";
                return false;
            }
        }
    }

    bool ParseObject(Value& out, int depth, std::string& err) {
        if (!Consume('{')) {
            err = "Expected '{'";
            return false;
        }
        Value::Object obj;
        SkipWs();
        if (Consume('}')) {
            out = Value(std::move(obj));
            return true;
        }
        while (true) {
            SkipWs();
            std::string key;
            if (!ParseString(key, err)) return false;
            SkipWs();
            if (!Consume(':')) {
                err = "Expected ':' after JSON object key";
                return false;
            }
            SkipWs();
            Value val;
            if (!ParseValue(val, depth + 1, err)) return false;
            // Overwrite if duplicate key appears (RFC 8259 last-wins).
            bool replaced = false;
            for (auto& kv : obj) {
                if (kv.first == key) {
                    kv.second = std::move(val);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                obj.emplace_back(std::move(key), std::move(val));
            }
            SkipWs();
            if (Consume('}')) {
                out = Value(std::move(obj));
                return true;
            }
            if (!Consume(',')) {
                err = "Expected ',' or '}' in JSON object";
                return false;
            }
        }
    }

    bool ParseLiteral(std::string_view lit) {
        if (src_.substr(pos_, lit.size()) == lit) {
            pos_ += lit.size();
            return true;
        }
        return false;
    }

    bool ParseValue(Value& out, int depth, std::string& err) {
        if (depth > kMaxDepth) {
            err = "JSON nesting depth exceeded";
            return false;
        }
        char c = 0;
        if (!Peek(c)) {
            err = "Unexpected end of JSON input";
            return false;
        }
        if (c == '"') {
            std::string s;
            if (!ParseString(s, err)) return false;
            out = Value(std::move(s));
            return true;
        }
        if (c == '{') return ParseObject(out, depth, err);
        if (c == '[') return ParseArray(out, depth, err);
        if (c == 't') {
            if (!ParseLiteral("true")) { err = "Invalid literal"; return false; }
            out = Value(true);
            return true;
        }
        if (c == 'f') {
            if (!ParseLiteral("false")) { err = "Invalid literal"; return false; }
            out = Value(false);
            return true;
        }
        if (c == 'n') {
            if (!ParseLiteral("null")) { err = "Invalid literal"; return false; }
            out = Value(nullptr);
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return ParseNumber(out, err);
        }
        err = "Unexpected character in JSON value";
        return false;
    }

    std::string_view src_;
    size_t pos_ = 0;
};

void AppendIndent(std::string& out, int spaces) {
    out.append(static_cast<size_t>(spaces), ' ');
}

void DumpImpl(const Value& v, int indent, int level, std::string& out) {
    switch (v.type()) {
        case Value::Type::Null:
            out += "null";
            break;
        case Value::Type::Bool:
            out += v.as_bool() ? "true" : "false";
            break;
        case Value::Type::Int: {
            char buf[32];
            auto res = std::to_chars(buf, buf + sizeof(buf), v.as_int64());
            out.append(buf, res.ptr);
            break;
        }
        case Value::Type::UInt: {
            char buf[32];
            auto res = std::to_chars(buf, buf + sizeof(buf), v.as_uint64());
            out.append(buf, res.ptr);
            break;
        }
        case Value::Type::Double: {
            double d = v.as_double();
            if (!std::isfinite(d)) {
                out += "null";
            } else {
                char buf[64];
                int n = std::snprintf(buf, sizeof(buf), "%.17g", d);
                if (n > 0) out.append(buf, static_cast<size_t>(n));
            }
            break;
        }
        case Value::Type::String:
            out += EscapeString(v.as_string());
            break;
        case Value::Type::Array: {
            const auto& arr = v.as_array();
            if (arr.empty()) {
                out += "[]";
                break;
            }
            out.push_back('[');
            for (size_t i = 0; i < arr.size(); ++i) {
                if (i > 0) out.push_back(',');
                if (indent > 0) {
                    out.push_back('\n');
                    AppendIndent(out, (level + 1) * indent);
                }
                DumpImpl(arr[i], indent, level + 1, out);
            }
            if (indent > 0) {
                out.push_back('\n');
                AppendIndent(out, level * indent);
            }
            out.push_back(']');
            break;
        }
        case Value::Type::Object: {
            const auto& obj = v.as_object();
            if (obj.empty()) {
                out += "{}";
                break;
            }
            out.push_back('{');
            for (size_t i = 0; i < obj.size(); ++i) {
                if (i > 0) out.push_back(',');
                if (indent > 0) {
                    out.push_back('\n');
                    AppendIndent(out, (level + 1) * indent);
                }
                out += EscapeString(obj[i].first);
                out.push_back(':');
                if (indent > 0) out.push_back(' ');
                DumpImpl(obj[i].second, indent, level + 1, out);
            }
            if (indent > 0) {
                out.push_back('\n');
                AppendIndent(out, level * indent);
            }
            out.push_back('}');
            break;
        }
    }
}

} // namespace

bool Parse(std::string_view text, Value& out_value, std::string& out_error) {
    // Strip UTF-8 BOM only? No, reject BOM in signed payloads; Parse itself expects clean UTF-8.
    Parser p(text);
    return p.ParseRoot(out_value, out_error);
}

std::string EscapeString(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

std::string Dump(const Value& value, int indent) {
    std::string out;
    out.reserve(256);
    DumpImpl(value, indent, 0, out);
    return out;
}

} // namespace tsde::updater::json
