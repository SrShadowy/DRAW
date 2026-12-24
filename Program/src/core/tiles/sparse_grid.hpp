#pragma once

#include "../base/types.hpp"
#include "tile.hpp"
#include <utility>
#include <unordered_map>
#include <vector>
#include <functional>

namespace Draw {

// Gerenciador de grade esparsa (Sparse Tile Grid) de alta densidade
class SparseGrid {
public:
    SparseGrid() noexcept = default;
    ~SparseGrid() noexcept = default;

    SparseGrid(const SparseGrid& other);
    SparseGrid& operator=(const SparseGrid& other);
    // Cópia que DIVIDE os ladrilhos com esta grade em vez de copiar os pixels (snapshot para leitura,
    // ex.: autosave). Custa um ponteiro por ladrilho. Enquanto as duas grades existirem, a que for
    // escrever num ladrilho dividido o copia antes (cópia na escrita), então nenhuma enxerga a
    // escrita da outra. Vale para todo acesso de escrita DESTA classe (GetTile não-const,
    // GetOrCreateTile, SetPixel, ForEachTile); Tiles() é só para leitura. Guardar um TilePtr de
    // Tiles() divide o ladrilho do mesmo jeito, com as mesmas regras de CanvasSnapshot.
    [[nodiscard]] SparseGrid ShareTiles() const;
    SparseGrid(SparseGrid&&) noexcept = default;
    SparseGrid& operator=(SparseGrid&&) noexcept = default;

    // Cálculo da chave unificada de 64 bits para um par (tile_x, tile_y)
    static constexpr uint64_t MakeKey(int32_t tx, int32_t ty) noexcept {
        return (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 32) |
               static_cast<uint64_t>(static_cast<uint32_t>(ty));
    }

    static constexpr int32_t KeyToTileX(uint64_t key) noexcept {
        return static_cast<int32_t>(static_cast<uint32_t>(key >> 32));
    }

    static constexpr int32_t KeyToTileY(uint64_t key) noexcept {
        return static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFF));
    }

    // Obter ladrilho existente (retorna nullptr se vazio). O não-const entrega o ladrilho para
    // escrita: se ele está dividido com um snapshot (ShareTiles) ou com o histórico, é copiado antes.
    // Só para ler numa grade não-const, use std::as_const: senão a cópia é à toa e, em laço paralelo,
    // duas threads mexeriam no mapa ao mesmo tempo.
    [[nodiscard]] Tile* GetTile(int32_t tx, int32_t ty);
    [[nodiscard]] const Tile* GetTile(int32_t tx, int32_t ty) const noexcept;

    // Obter ou criar ladrilho sob demanda (para operações de pintura)
    [[nodiscard]] Tile* GetOrCreateTile(int32_t tx, int32_t ty);
    // Põe na grade um ladrilho já alocado por quem chama (ex.: vários criados em paralelo). Só para
    // posição que ainda não tem ladrilho; se já houver, o existente fica e é devolvido.
    Tile* InsertTile(int32_t tx, int32_t ty, TilePtr tile);

    // Troca (ou cria) o ladrilho da posição por um já pronto. Devolve o que ficou na grade.
    Tile* SetTile(int32_t tx, int32_t ty, TilePtr tile);

    // O ladrilho `key` DIVIDIDO com esta grade (nullptr se não existe), sem copiar: ver ShareTiles.
    [[nodiscard]] TilePtr SharedTile(uint64_t key) const noexcept;
    // Retrato de `key` antes de escrever nele (o "antes" do desfazer; nullptr se não existe). Já
    // dividido, é o próprio ladrilho, e a escrita copia; só desta grade, é uma cópia, e a escrita vai no
    // lugar. De um jeito ou de outro, uma cópia por ladrilho. Peça ANTES do ladrilho de escrita.
    [[nodiscard]] TilePtr SnapshotTile(uint64_t key) const;

    // Remoção e liberação de ladrilho
    void RemoveTile(int32_t tx, int32_t ty) noexcept;

    // Acesso direto por coordenada de pixel do Canvas
    [[nodiscard]] Color32 GetPixel(int32_t x, int32_t y) const noexcept;
    void SetPixel(int32_t x, int32_t y, Color32 color);

    // Iteração sobre ladrilhos ativos
    void ForEachTile(const std::function<void(int32_t tx, int32_t ty, Tile& tile)>& fn);
    void ForEachTileConst(const std::function<void(int32_t tx, int32_t ty, const Tile& tile)>& fn) const;

    // Métricas de memória
    [[nodiscard]] size_t ActiveTileCount() const noexcept { return tiles_.size(); }
    [[nodiscard]] size_t MemoryUsageBytes() const noexcept { return tiles_.size() * Tile::BYTE_SIZE; }

    // Limpeza total
    void Clear() noexcept;

    // Compactação: remove blocos que ficaram 100% transparentes
    size_t PruneEmptyTiles() noexcept;

    // Retorna o bounding box exato em pixels de todos os pixels não transparentes (alpha > 0)
    [[nodiscard]] RectI ContentBounds() const noexcept;

    // Translação determinística e sem perda: desloca toda a grade por (dx, dy) pixels
    [[nodiscard]] SparseGrid Translated(int32_t dx, int32_t dy) const;

    // Acesso direto de leitura aos ladrilhos alocados
    [[nodiscard]] const std::unordered_map<uint64_t, TilePtr>& Tiles() const noexcept { return tiles_; }

private:
    // Ladrilho pronto para escrita: destaca a cópia se ele está dividido com outra grade.
    [[nodiscard]] static Tile* WritableTile(TilePtr& tile);

    std::unordered_map<uint64_t, TilePtr> tiles_;
};

} // namespace Draw
