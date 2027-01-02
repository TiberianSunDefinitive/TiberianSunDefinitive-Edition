#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tsde::updater::json {

class Value {
public:
    enum class Type {
        Null,
        Bool,
        Int,
        UInt,
        Double,
        String,
        Array,
        Object,
    };

    using Array = std::vector<Value>;
    using Object = std::vector<std::pair<std::string, Value>>;

    Value() = default;
    Value(std::nullptr_t) : type_(Type::Null) {}
    Value(bool b) : type_(Type::Bool), bool_val_(b) {}
    Value(int v) : type_(Type::Int), int_val_(v) {}
    Value(int64_t v) : type_(Type::Int), int_val_(v) {}
    Value(uint32_t v) : type_(Type::UInt), uint_val_(v) {}
    Value(uint64_t v) : type_(Type::UInt), uint_val_(v) {}
    Value(double v) : type_(Type::Double), double_val_(v) {}
    Value(const char* s) : type_(Type::String), str_val_(s ? s : "") {}
    Value(std::string s) : type_(Type::String), str_val_(std::move(s)) {}
    Value(std::string_view s) : type_(Type::String), str_val_(s) {}
    Value(Array a) : type_(Type::Array), arr_val_(std::move(a)) {}
    Value(Object o) : type_(Type::Object), obj_val_(std::move(o)) {}

    static Value MakeArray() { return Value(Array{}); }
    static Value MakeObject() { return Value(Object{}); }

    [[nodiscard]] Type type() const noexcept { return type_; }
    [[nodiscard]] bool is_null() const noexcept { return type_ == Type::Null; }
    [[nodiscard]] bool is_bool() const noexcept { return type_ == Type::Bool; }
    [[nodiscard]] bool is_number() const noexcept {
        return type_ == Type::Int || type_ == Type::UInt || type_ == Type::Double;
    }
    [[nodiscard]] bool is_string() const noexcept { return type_ == Type::String; }
    [[nodiscard]] bool is_array() const noexcept { return type_ == Type::Array; }
    [[nodiscard]] bool is_object() const noexcept { return type_ == Type::Object; }

    [[nodiscard]] bool as_bool(bool def = false) const noexcept {
        return type_ == Type::Bool ? bool_val_ : def;
    }
    [[nodiscard]] int64_t as_int64(int64_t def = 0) const noexcept {
        if (type_ == Type::Int) return int_val_;
        if (type_ == Type::UInt) return static_cast<int64_t>(uint_val_);
        if (type_ == Type::Double) return static_cast<int64_t>(double_val_);
        return def;
    }
    [[nodiscard]] uint64_t as_uint64(uint64_t def = 0) const noexcept {
        if (type_ == Type::UInt) return uint_val_;
        if (type_ == Type::Int && int_val_ >= 0) return static_cast<uint64_t>(int_val_);
        if (type_ == Type::Double && double_val_ >= 0.0) return static_cast<uint64_t>(double_val_);
        return def;
    }
    [[nodiscard]] double as_double(double def = 0.0) const noexcept {
        if (type_ == Type::Double) return double_val_;
        if (type_ == Type::Int) return static_cast<double>(int_val_);
        if (type_ == Type::UInt) return static_cast<double>(uint_val_);
        return def;
    }
    [[nodiscard]] const std::string& as_string() const noexcept { return str_val_; }
    [[nodiscard]] const Array& as_array() const noexcept { return arr_val_; }
    [[nodiscard]] Array& as_array() noexcept { return arr_val_; }
    [[nodiscard]] const Object& as_object() const noexcept { return obj_val_; }
    [[nodiscard]] Object& as_object() noexcept { return obj_val_; }

    void push_back(Value v) {
        if (type_ != Type::Array) {
            type_ = Type::Array;
            arr_val_.clear();
        }
        arr_val_.push_back(std::move(v));
    }

    void set(std::string key, Value v) {
        if (type_ != Type::Object) {
            type_ = Type::Object;
            obj_val_.clear();
        }
        for (auto& kv : obj_val_) {
            if (kv.first == key) {
                kv.second = std::move(v);
                return;
            }
        }
        obj_val_.emplace_back(std::move(key), std::move(v));
    }

    [[nodiscard]] const Value* find(std::string_view key) const noexcept {
        if (type_ != Type::Object) return nullptr;
        for (const auto& kv : obj_val_) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }

    [[nodiscard]] std::string get_string(std::string_view key, std::string_view def = {}) const {
        if (const Value* v = find(key); v && v->is_string()) return v->as_string();
        return std::string(def);
    }

    [[nodiscard]] bool get_bool(std::string_view key, bool def = false) const {
        if (const Value* v = find(key); v && v->is_bool()) return v->as_bool();
        return def;
    }

    [[nodiscard]] int64_t get_int64(std::string_view key, int64_t def = 0) const {
        if (const Value* v = find(key); v && v->is_number()) return v->as_int64(def);
        return def;
    }

    [[nodiscard]] uint64_t get_uint64(std::string_view key, uint64_t def = 0) const {
        if (const Value* v = find(key); v && v->is_number()) return v->as_uint64(def);
        return def;
    }

private:
    Type type_ = Type::Null;
    bool bool_val_ = false;
    int64_t int_val_ = 0;
    uint64_t uint_val_ = 0;
    double double_val_ = 0.0;
    std::string str_val_;
    Array arr_val_;
    Object obj_val_;
};

// Parse strict UTF-8 JSON (rejects trailing garbage, invalid escapes, excessive nesting).
bool Parse(std::string_view text, Value& out_value, std::string& out_error);

// Serialize to deterministic UTF-8 JSON (LF line endings, no BOM).
// indent = 0 produces compact JSON; indent = 2 produces pretty JSON.
std::string Dump(const Value& value, int indent = 0);

// Escape a single JSON string (including surrounding quotes).
std::string EscapeString(std::string_view s);

} // namespace tsde::updater::json
