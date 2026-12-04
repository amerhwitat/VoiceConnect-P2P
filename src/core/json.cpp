#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vc {
namespace {

const Json kNull;

void escapeTo(std::string& out, const std::string& s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

struct Parser {
    const char* p;
    const char* end;
    std::string err;

    void skip() {
        while (p < end) {
            char c = *p;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++p;
            } else if (c == '/' && p + 1 < end && p[1] == '/') {
                while (p < end && *p != '\n') ++p;
            } else {
                break;
            }
        }
    }

    bool fail(const char* msg) {
        if (err.empty()) err = msg;
        return false;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseString(std::string& out) {
        if (p >= end || *p != '"') return fail("expected string");
        ++p;
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= end) return fail("truncated escape");
                char e = *p++;
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (end - p < 4) return fail("bad \\u");
                        unsigned cp = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = *p++;
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
                            else return fail("bad hex");
                        }
                        if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                            const char* save = p;
                            p += 2;
                            unsigned lo = 0;
                            bool ok = true;
                            for (int i = 0; i < 4; ++i) {
                                char h = *p++;
                                lo <<= 4;
                                if (h >= '0' && h <= '9') lo |= static_cast<unsigned>(h - '0');
                                else if (h >= 'a' && h <= 'f') lo |= static_cast<unsigned>(h - 'a' + 10);
                                else if (h >= 'A' && h <= 'F') lo |= static_cast<unsigned>(h - 'A' + 10);
                                else { ok = false; break; }
                            }
                            if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                p = save;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return fail("unknown escape");
                }
            } else {
                out.push_back(c);
            }
        }
        return fail("unterminated string");
    }

    bool parseValue(Json& out, int depth) {
        if (depth > 64) return fail("nesting too deep");
        skip();
        if (p >= end) return fail("unexpected end");
        char c = *p;
        if (c == '{') {
            ++p;
            out = Json::object();
            skip();
            if (p < end && *p == '}') { ++p; return true; }
            while (true) {
                skip();
                std::string key;
                if (!parseString(key)) return false;
                skip();
                if (p >= end || *p != ':') return fail("expected ':'");
                ++p;
                Json v;
                if (!parseValue(v, depth + 1)) return false;
                out.set(key, std::move(v));
                skip();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; return true; }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            ++p;
            out = Json::array();
            skip();
            if (p < end && *p == ']') { ++p; return true; }
            while (true) {
                Json v;
                if (!parseValue(v, depth + 1)) return false;
                out.push(std::move(v));
                skip();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; return true; }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            std::string s;
            if (!parseString(s)) return false;
            out = Json(std::move(s));
            return true;
        }
        if (!std::strncmp(p, "true", 4) && end - p >= 4) { p += 4; out = Json(true); return true; }
        if (!std::strncmp(p, "false", 5) && end - p >= 5) { p += 5; out = Json(false); return true; }
        if (!std::strncmp(p, "null", 4) && end - p >= 4) { p += 4; out = Json(nullptr); return true; }
        {
            char* q = nullptr;
            std::string tmp(p, static_cast<size_t>(end - p));
            double d = std::strtod(tmp.c_str(), &q);
            if (q && q != tmp.c_str()) {
                p += (q - tmp.c_str());
                out = Json(d);
                return true;
            }
        }
        return fail("invalid value");
    }
};

}  // namespace

bool Json::has(const std::string& key) const {
    if (type_ != Type::Object) return false;
    for (const auto& kv : obj_)
        if (kv.first == key) return true;
    return false;
}

const Json& Json::operator[](const std::string& key) const {
    if (type_ == Type::Object) {
        for (const auto& kv : obj_)
            if (kv.first == key) return kv.second;
    }
    return kNull;
}

Json& Json::operator[](const std::string& key) {
    if (type_ != Type::Object) { type_ = Type::Object; obj_.clear(); }
    for (auto& kv : obj_)
        if (kv.first == key) return kv.second;
    obj_.emplace_back(key, Json());
    return obj_.back().second;
}

void Json::set(const std::string& key, Json value) { (*this)[key] = std::move(value); }

void Json::erase(const std::string& key) {
    for (auto it = obj_.begin(); it != obj_.end(); ++it) {
        if (it->first == key) { obj_.erase(it); return; }
    }
}

std::vector<std::string> Json::keys() const {
    std::vector<std::string> out;
    out.reserve(obj_.size());
    for (const auto& kv : obj_) out.push_back(kv.first);
    return out;
}

const Json& Json::at(size_t i) const {
    if (type_ == Type::Array && i < arr_.size()) return arr_[i];
    return kNull;
}

Json& Json::at(size_t i) {
    if (type_ != Type::Array) { type_ = Type::Array; arr_.clear(); }
    if (i >= arr_.size()) arr_.resize(i + 1);
    return arr_[i];
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            char buf[64];
            if (std::isfinite(num_) && std::fabs(num_) < 9e15 && num_ == std::floor(num_)) {
                std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(num_));
            } else {
                std::snprintf(buf, sizeof(buf), "%.10g", num_);
            }
            out += buf;
            break;
        }
        case Type::String: escapeTo(out, str_); break;
        case Type::Array: {
            out.push_back('[');
            for (size_t i = 0; i < arr_.size(); ++i) {
                if (i) out.push_back(',');
                if (indent > 0) { out.push_back('\n'); out.append(static_cast<size_t>(indent * (depth + 1)), ' '); }
                arr_[i].dumpTo(out, indent, depth + 1);
            }
            if (indent > 0 && !arr_.empty()) { out.push_back('\n'); out.append(static_cast<size_t>(indent * depth), ' '); }
            out.push_back(']');
            break;
        }
        case Type::Object: {
            out.push_back('{');
            for (size_t i = 0; i < obj_.size(); ++i) {
                if (i) out.push_back(',');
                if (indent > 0) { out.push_back('\n'); out.append(static_cast<size_t>(indent * (depth + 1)), ' '); }
                escapeTo(out, obj_[i].first);
                out += indent > 0 ? ": " : ":";
                obj_[i].second.dumpTo(out, indent, depth + 1);
            }
            if (indent > 0 && !obj_.empty()) { out.push_back('\n'); out.append(static_cast<size_t>(indent * depth), ' '); }
            out.push_back('}');
            break;
        }
    }
}

std::string Json::dump(int indent) const {
    std::string out;
    out.reserve(256);
    dumpTo(out, indent, 0);
    return out;
}

Json Json::parse(const std::string& text, std::string* error) {
    Parser p{text.c_str(), text.c_str() + text.size(), {}};
    Json out;
    if (!p.parseValue(out, 0)) {
        if (error) *error = p.err.empty() ? "parse error" : p.err;
        return Json();
    }
    if (error) error->clear();
    return out;
}

}  // namespace vc
