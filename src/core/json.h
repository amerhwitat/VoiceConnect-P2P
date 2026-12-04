// VoiceConnect P2P - minimal, dependency-free JSON value / parser / writer.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace vc {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool v) : type_(Type::Bool), bool_(v) {}
    Json(int v) : type_(Type::Number), num_(static_cast<double>(v)) {}
    Json(unsigned v) : type_(Type::Number), num_(static_cast<double>(v)) {}
    Json(int64_t v) : type_(Type::Number), num_(static_cast<double>(v)) {}
    Json(uint64_t v) : type_(Type::Number), num_(static_cast<double>(v)) {}
    Json(double v) : type_(Type::Number), num_(v) {}
    Json(const char* v) : type_(Type::String), str_(v ? v : "") {}
    Json(std::string v) : type_(Type::String), str_(std::move(v)) {}

    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }
    bool isString() const { return type_ == Type::String; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isBool() const { return type_ == Type::Bool; }

    bool asBool(bool def = false) const { return type_ == Type::Bool ? bool_ : (type_ == Type::Number ? num_ != 0.0 : def); }
    double asDouble(double def = 0.0) const { return type_ == Type::Number ? num_ : def; }
    int64_t asInt(int64_t def = 0) const { return type_ == Type::Number ? static_cast<int64_t>(num_) : def; }
    uint64_t asUInt(uint64_t def = 0) const { return type_ == Type::Number && num_ >= 0 ? static_cast<uint64_t>(num_) : def; }
    std::string asString(const std::string& def = std::string()) const { return type_ == Type::String ? str_ : def; }

    // Object access (returns a shared null value when missing).
    bool has(const std::string& key) const;
    const Json& operator[](const std::string& key) const;
    Json& operator[](const std::string& key);
    void set(const std::string& key, Json value);
    void erase(const std::string& key);
    const std::vector<std::pair<std::string, Json>>& items() const { return obj_; }
    std::vector<std::string> keys() const;

    // Array access.
    size_t size() const { return type_ == Type::Array ? arr_.size() : (type_ == Type::Object ? obj_.size() : 0); }
    const Json& at(size_t i) const;
    Json& at(size_t i);
    void push(Json value) { type_ = Type::Array; arr_.push_back(std::move(value)); }
    const std::vector<Json>& elements() const { return arr_; }

    std::string dump(int indent = 2) const;
    static Json parse(const std::string& text, std::string* error = nullptr);

    bool getBool(const std::string& key, bool def = false) const { return has(key) ? (*this)[key].asBool(def) : def; }
    int64_t getInt(const std::string& key, int64_t def = 0) const { return has(key) ? (*this)[key].asInt(def) : def; }
    double getDouble(const std::string& key, double def = 0.0) const { return has(key) ? (*this)[key].asDouble(def) : def; }
    std::string getString(const std::string& key, const std::string& def = std::string()) const {
        return has(key) ? (*this)[key].asString(def) : def;
    }

private:
    void dumpTo(std::string& out, int indent, int depth) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0.0;
    std::string str_;
    std::vector<Json> arr_;
    std::vector<std::pair<std::string, Json>> obj_;
};

}  // namespace vc
