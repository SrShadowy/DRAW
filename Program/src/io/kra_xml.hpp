#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Draw {

// Um elemento do maindoc.xml do Krita: nome, atributos e filhos (o texto entre eles não interessa).
struct KraNode {
    std::string tag;
    std::unordered_map<std::string, std::string> attrs;
    std::vector<KraNode> children;
};

[[nodiscard]] bool ParseXmlElement(std::string_view xml, size_t& pos, KraNode& out);

[[nodiscard]] const KraNode* FindChildByTag(const KraNode& node, std::string_view tag) noexcept;
[[nodiscard]] std::string AttrStr(const KraNode& node, const char* key, const char* def = "");
[[nodiscard]] int32_t AttrInt(const KraNode& node, const char* key, int32_t def = 0) noexcept;
[[nodiscard]] double AttrDouble(const KraNode& node, const char* key, double def) noexcept;

} // namespace Draw
