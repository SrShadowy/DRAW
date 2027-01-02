#pragma once

#include "big_endian_cursor.hpp"
#include "big_endian_writer.hpp"
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Draw {

// O "descritor" do Photoshop: uma árvore de pares chave/valor, usada pelos efeitos de camada. Só os tipos
// que os efeitos usam; qualquer outro faz a leitura inteira falhar (não há como saber o tamanho dele).
struct PsdDescriptorValue {
    std::string type;                        // "Objc", "VlLs", "bool", "doub", "UntF", "long", "enum", "TEXT"
    std::string key;                         // vazio dentro de lista
    double number = 0;                       // número, ou 1/0 no sim/não
    std::string token;                       // valor do "enum"
    std::vector<PsdDescriptorValue> items;   // de objeto e de lista

    // Filho com essa chave (nulo = não há).
    [[nodiscard]] const PsdDescriptorValue* Find(std::string_view name) const noexcept;
    [[nodiscard]] double NumberOf(std::string_view name, double fallback) const noexcept;
    [[nodiscard]] std::string_view TokenOf(std::string_view name) const noexcept;
};

// Lê o descritor que começa em `cur`. false = truncado, fundo demais, grande demais ou com tipo desconhecido.
[[nodiscard]] bool ReadPsdDescriptor(BigEndianCursor& cur, PsdDescriptorValue& out);

// Escrita, na mesma ordem do arquivo: objeto = PsdWriteObjectHead e `count` campos em seguida.
void PsdWriteKey(BigEndianWriter& out, std::string_view key);   // chave de 4 letras ou por extenso
void PsdWriteObjectHead(BigEndianWriter& out, std::string_view class_id, uint32_t count);
void PsdWriteBool(BigEndianWriter& out, std::string_view key, bool value);
void PsdWriteEnum(BigEndianWriter& out, std::string_view key, std::string_view type, std::string_view value);
void PsdWriteUnit(BigEndianWriter& out, std::string_view key, std::string_view unit, double value);
void PsdWriteDouble(BigEndianWriter& out, std::string_view key, double value);

} // namespace Draw
