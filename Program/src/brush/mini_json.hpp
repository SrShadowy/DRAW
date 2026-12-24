#pragma once

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace Draw::MiniJson {

// JSON mínimo dos presets de pincel (draw_brushes.json): objetos, arrays, strings, números, bool.
// Extraído de brush_preset_json.cpp sem mudança de comportamento (teto G5).

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::unordered_map<std::string, JsonValue>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> data{nullptr};
};

// Teto de aninhamento aceito pelo parser: o JSON de pincel é raso, e um arquivo hostil com
// milhões de '[' não pode derrubar a pilha do DRAW.
inline constexpr int kMaxJsonDepth = 64;

void AppendEscapedJsonString(std::string& out, const std::string& text);
[[nodiscard]] bool ParseJson(const std::string& src, JsonValue& out);

[[nodiscard]] std::string ReadString(const JsonObject& obj, const char* key);
[[nodiscard]] double ReadDouble(const JsonObject& obj, const char* key, double def);
[[nodiscard]] int ReadInt(const JsonObject& obj, const char* key, int def);
[[nodiscard]] bool ReadBool(const JsonObject& obj, const char* key, bool def);
// Array de strings (itens que não são string são ignorados); chave ausente = vazio.
[[nodiscard]] std::vector<std::string> ReadStringArray(const JsonObject& obj, const char* key);

} // namespace Draw::MiniJson
