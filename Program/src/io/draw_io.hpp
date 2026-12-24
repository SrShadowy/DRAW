#pragma once

#include "../core/base/types.hpp"
#include "../core/canvas/canvas.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// Problemas recuperaveis encontrados ao carregar: o documento abre, mas o usuario precisa saber.
struct DrawLoadReport {
    // Tiles com tamanho declarado invalido ou zlib corrompido: ficam em branco no documento.
    uint32_t dropped_tiles = 0;
    // O que o arquivo tinha e o DRAW não abre (.kra e .psd): uma linha por item, já
    // em texto para mostrar a quem abriu, por exemplo "Contorno (camada vetorial)".
    std::vector<std::string> unsupported_items;
    // O que o DRAW abriria mas estava ilegível no arquivo (.kra e .psd), por exemplo "Rosto (máscara)".
    std::vector<std::string> damaged_items;
    // O que abriu, mas aparece diferente do original (.kra e .psd): modos de mesclagem sem par.
    std::vector<std::string> changed_items;
};

// Serializador e Desserializador de alta performance do formato nativo .draw
class DrawIO {
public:
    static Status Save(const std::string& filepath, const Canvas& canvas);
    static Status Load(const std::string& filepath, Canvas& out_canvas,
                       DrawLoadReport* report = nullptr);

    // Mesmo formato, em memoria (F14/C0: snapshot de entrada na sala do Draw Coop). Bytes
    // identicos aos de Save(). A entrada de LoadFromBuffer e tratada como NAO confiavel.
    static Status SaveToBuffer(const Canvas& canvas, std::vector<uint8_t>& out_bytes);
    static Status LoadFromBuffer(const uint8_t* data, size_t size, Canvas& out_canvas,
                                 DrawLoadReport* report = nullptr);
};

} // namespace Draw
