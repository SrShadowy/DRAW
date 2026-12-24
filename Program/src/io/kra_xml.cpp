#include "kra_xml.hpp"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <utility>

namespace Draw {

namespace {

// Cada pasta do Krita gasta dois níveis. O arquivo é entrada não confiável: sem teto, elementos
// aninhados sem fim estouram a pilha.
constexpr int kMaxXmlDepth = 512;

std::string UnescapeXml(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (size_t i = 0; i < sv.size(); ++i) {
        if (sv[i] != '&') {
            out.push_back(sv[i]);
            continue;
        }
        const size_t semi = sv.find(';', i + 1);
        if (semi == std::string_view::npos) {
            out.push_back('&');
            continue;
        }
        const std::string_view ent = sv.substr(i + 1, semi - i - 1);
        if (ent == "amp") out.push_back('&');
        else if (ent == "lt") out.push_back('<');
        else if (ent == "gt") out.push_back('>');
        else if (ent == "quot") out.push_back('"');
        else if (ent == "apos") out.push_back('\'');
        else out.append(sv.substr(i, semi - i + 1));
        i = semi;
    }
    return out;
}

void SkipXmlWs(std::string_view xml, size_t& pos) noexcept {
    while (pos < xml.size() && std::isspace(static_cast<unsigned char>(xml[pos]))) {
        ++pos;
    }
}

void ParseXmlAttributes(std::string_view body, std::unordered_map<std::string, std::string>& attrs) {
    size_t pos = 0;
    while (pos < body.size()) {
        SkipXmlWs(body, pos);
        if (pos >= body.size()) break;
        const size_t eq = body.find('=', pos);
        if (eq == std::string_view::npos) break;
        std::string key(body.substr(pos, eq - pos));
        while (!key.empty() && std::isspace(static_cast<unsigned char>(key.back()))) {
            key.pop_back();
        }
        pos = eq + 1;
        SkipXmlWs(body, pos);
        if (pos >= body.size() || (body[pos] != '"' && body[pos] != '\'')) break;
        const char quote = body[pos++];
        const size_t end_q = body.find(quote, pos);
        if (end_q == std::string_view::npos) break;
        attrs[std::move(key)] = UnescapeXml(body.substr(pos, end_q - pos));
        pos = end_q + 1;
    }
}

bool ParseXmlElementAt(std::string_view xml, size_t& pos, KraNode& out, int depth) {
    if (depth > kMaxXmlDepth) {
        return false;
    }
    while (pos < xml.size()) {
        const size_t lt = xml.find('<', pos);
        if (lt == std::string_view::npos) return false;
        pos = lt + 1;
        if (pos >= xml.size()) return false;
        if (xml[pos] == '?' || xml[pos] == '!') {
            if (xml.compare(pos, 3, "!--") == 0) {
                const size_t end_c = xml.find("-->", pos + 3);
                if (end_c == std::string_view::npos) return false;
                pos = end_c + 3;
            } else {
                const size_t gt = xml.find('>', pos);
                if (gt == std::string_view::npos) return false;
                pos = gt + 1;
            }
            continue;
        }
        if (xml[pos] == '/') {
            return false;
        }
        break;
    }

    const size_t tag_start = pos;
    while (pos < xml.size() && !std::isspace(static_cast<unsigned char>(xml[pos]))
           && xml[pos] != '>' && xml[pos] != '/') {
        ++pos;
    }
    out.tag.assign(xml.substr(tag_start, pos - tag_start));

    const size_t gt = xml.find('>', pos);
    if (gt == std::string_view::npos) return false;
    const bool self_closing = (gt > pos && xml[gt - 1] == '/');
    const size_t attr_end = self_closing ? (gt - 1) : gt;
    ParseXmlAttributes(xml.substr(pos, attr_end - pos), out.attrs);
    pos = gt + 1;
    if (self_closing) {
        return true;
    }

    while (pos < xml.size()) {
        const size_t next_lt = xml.find('<', pos);
        if (next_lt == std::string_view::npos) break;
        if (next_lt + 1 < xml.size() && xml[next_lt + 1] == '/') {
            const size_t close_gt = xml.find('>', next_lt);
            pos = (close_gt == std::string_view::npos) ? xml.size() : (close_gt + 1);
            return true;
        }
        pos = next_lt;
        KraNode child;
        if (ParseXmlElementAt(xml, pos, child, depth + 1)) {
            out.children.push_back(std::move(child));
        } else {
            ++pos;
        }
    }
    return true;
}

} // namespace

bool ParseXmlElement(std::string_view xml, size_t& pos, KraNode& out) {
    return ParseXmlElementAt(xml, pos, out, 0);
}

const KraNode* FindChildByTag(const KraNode& node, std::string_view tag) noexcept {
    for (const KraNode& c : node.children) {
        if (c.tag == tag) return &c;
    }
    return nullptr;
}

std::string AttrStr(const KraNode& node, const char* key, const char* def) {
    auto it = node.attrs.find(key);
    return (it != node.attrs.end()) ? it->second : std::string(def);
}

int32_t AttrInt(const KraNode& node, const char* key, int32_t def) noexcept {
    auto it = node.attrs.find(key);
    if (it == node.attrs.end() || it->second.empty()) return def;
    int32_t val = def;
    std::from_chars(it->second.data(), it->second.data() + it->second.size(), val);
    return val;
}

double AttrDouble(const KraNode& node, const char* key, double def) noexcept {
    auto it = node.attrs.find(key);
    if (it == node.attrs.end() || it->second.empty()) return def;
    char* end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    return (end != it->second.c_str() && v > 0) ? v : def;
}

} // namespace Draw
