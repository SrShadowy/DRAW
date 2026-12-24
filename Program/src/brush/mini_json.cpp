#include "mini_json.hpp"

#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdio>

namespace Draw::MiniJson {

namespace {

constexpr int kHexRadix = 16;

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : src_(src) {}

    bool Parse(JsonValue& out) {
        SkipWhitespace();
        if (!ParseValue(out)) {
            return false;
        }
        SkipWhitespace();
        return pos_ == src_.size();
    }

private:
    const std::string& src_;
    size_t pos_ = 0;
    int depth_ = 0;

    struct DepthGuard {
        explicit DepthGuard(int& depth) : depth_(depth) { ++depth_; }
        ~DepthGuard() { --depth_; }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;
        int& depth_;
    };

    void SkipWhitespace() noexcept {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
    }

    bool ParseValue(JsonValue& out) {
        SkipWhitespace();
        if (pos_ >= src_.size()) {
            return false;
        }
        const char ch = src_[pos_];
        if (ch == '{') return ParseObject(out);
        if (ch == '[') return ParseArray(out);
        if (ch == '"') {
            std::string str;
            if (!ParseString(str)) return false;
            out.data = std::move(str);
            return true;
        }
        if (ch == 't' && src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.data = true;
            return true;
        }
        if (ch == 'f' && src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.data = false;
            return true;
        }
        if (ch == 'n' && src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.data = nullptr;
            return true;
        }
        if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch))) {
            return ParseNumber(out);
        }
        return false;
    }

    static void AppendUtf8CodePoint(std::string& out, uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool ParseString(std::string& out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            const char ch = src_[pos_++];
            if (ch == '"') {
                return true;
            }
            if (ch != '\\') {
                out.push_back(ch);
                continue;
            }
            if (pos_ >= src_.size()) {
                return false;
            }
            const char esc = src_[pos_++];
            switch (esc) {
                case '"':  out.push_back('"');  break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/');  break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    if (pos_ + 4 > src_.size()) return false;
                    const char* hex_begin = src_.data() + pos_;
                    uint32_t cp = 0;
                    const auto res = std::from_chars(hex_begin, hex_begin + 4, cp, kHexRadix);
                    if (res.ec != std::errc{} || res.ptr != hex_begin + 4) return false;
                    pos_ += 4;
                    AppendUtf8CodePoint(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const char* start = src_.data() + pos_;
        const char* end = src_.data() + src_.size();
        double val = 0.0;
        const auto res = std::from_chars(start, end, val);
        if (res.ec != std::errc{} || res.ptr == start) {
            return false;
        }
        pos_ = static_cast<size_t>(res.ptr - src_.data());
        out.data = val;
        return true;
    }

    bool ParseArray(JsonValue& out) {
        if (depth_ >= kMaxJsonDepth) {
            return false;
        }
        DepthGuard guard(depth_);
        ++pos_; // '['
        JsonArray arr;
        SkipWhitespace();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            out.data = std::move(arr);
            return true;
        }
        while (pos_ < src_.size()) {
            JsonValue elem;
            if (!ParseValue(elem)) return false;
            arr.push_back(std::move(elem));
            SkipWhitespace();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                out.data = std::move(arr);
                return true;
            }
            return false;
        }
        return false;
    }

    bool ParseObject(JsonValue& out) {
        if (depth_ >= kMaxJsonDepth) {
            return false;
        }
        DepthGuard guard(depth_);
        ++pos_; // '{'
        JsonObject obj;
        SkipWhitespace();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            out.data = std::move(obj);
            return true;
        }
        while (pos_ < src_.size()) {
            SkipWhitespace();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWhitespace();
            if (pos_ >= src_.size() || src_[pos_] != ':') return false;
            ++pos_;
            JsonValue val;
            if (!ParseValue(val)) return false;
            obj[std::move(key)] = std::move(val);
            SkipWhitespace();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                out.data = std::move(obj);
                return true;
            }
            return false;
        }
        return false;
    }
};

template <typename T>
T ReadField(const JsonObject& obj, const char* key, T def = T{}) {
    auto it = obj.find(key);
    if (it != obj.end()) {
        if (const auto* val = std::get_if<T>(&it->second.data)) {
            return *val;
        }
    }
    return def;
}

} // namespace

void AppendEscapedJsonString(std::string& out, const std::string& text) {
    out.push_back('"');
    for (unsigned char ch : text) {
        switch (ch) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (ch < 0x20) {
                    char esc[8];
                    std::snprintf(esc, sizeof(esc), "\\u%04x", ch);
                    out += esc;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}


bool ParseJson(const std::string& src, JsonValue& out) {
    JsonParser parser(src);
    return parser.Parse(out);
}

std::string ReadString(const JsonObject& obj, const char* key) {
    return ReadField<std::string>(obj, key, "");
}

double ReadDouble(const JsonObject& obj, const char* key, double def) {
    return ReadField<double>(obj, key, def);
}

int ReadInt(const JsonObject& obj, const char* key, int def) {
    return static_cast<int>(ReadField<double>(obj, key, static_cast<double>(def)));
}

bool ReadBool(const JsonObject& obj, const char* key, bool def) {
    return ReadField<bool>(obj, key, def);
}

std::vector<std::string> ReadStringArray(const JsonObject& obj, const char* key) {
    std::vector<std::string> out;
    const auto it = obj.find(key);
    if (it == obj.end()) return out;
    if (const auto* arr = std::get_if<JsonArray>(&it->second.data)) {
        for (const JsonValue& item : *arr) {
            if (const auto* text = std::get_if<std::string>(&item.data)) out.push_back(*text);
        }
    }
    return out;
}

} // namespace Draw::MiniJson
