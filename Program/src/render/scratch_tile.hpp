#pragma once

#include "../core/base/thread_scratch.hpp"
#include "../core/tiles/tile.hpp"
#include <memory>
#include <utility>
#include <vector>

namespace Draw::RendererDetail {

// Ladrilho de rascunho emprestado da thread, com lixo dentro: quem usa limpa o trecho que vai ler.
// Alocar e zerar 256 KB a cada toque custa mais que compor o trecho de um pincel pequeno.
class ScratchTile {
public:
    ScratchTile() {
        std::vector<Buffer>& free = Free();
        if (!free.empty()) {
            pixels_ = std::move(free.back());
            free.pop_back();
        } else {
            pixels_ = std::make_unique<Color32[]>(Tile::PIXEL_COUNT);
        }
    }
    ~ScratchTile() { Free().push_back(std::move(pixels_)); }
    ScratchTile(const ScratchTile&) = delete;
    ScratchTile& operator=(const ScratchTile&) = delete;

    [[nodiscard]] Color32* Data() noexcept { return pixels_.get(); }

private:
    using Buffer = std::unique_ptr<Color32[]>;
    static std::vector<Buffer>& Free() {
        static ThreadScratch<std::vector<Buffer>> free;
        return free.Get();
    }
    Buffer pixels_;
};

} // namespace Draw::RendererDetail
