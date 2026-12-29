#pragma once

#include "gpu_context.hpp"
#include "gpu_handles.hpp"
#include "gpu_status.hpp"
#include "gpu_surface_target.hpp"
#include "gpu_tile_landing.hpp"
#include "gpu_tile_readback.hpp"
#include "../../core/canvas/view_state.hpp"
#include "../../core/tiles/sparse_grid.hpp"

#include <QRect>
#include <QSize>
#include <QString>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if QT_CONFIG(opengl)

class QPainter;

namespace Draw {

class Canvas;
class GpuStrokeView;
class Layer;

namespace Gpu {

// Retângulo em pixels da folha, x1/y1 exclusivos.
struct Box {
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = 0;
    int32_t y1 = 0;
    [[nodiscard]] bool Empty() const noexcept { return x1 <= x0 || y1 <= y0; }
    [[nodiscard]] int32_t Width() const noexcept { return x1 - x0; }
    [[nodiscard]] int32_t Height() const noexcept { return y1 - y0; }
    void Include(const Box& other) noexcept;
};

// Um trecho de um ladrilho em que a placa está à frente da memória: é para onde os pixels voltam.
// Limites em pixels da folha, INCLUSIVOS (como o TileWorkItem do carimbo).
struct TileRegion {
    Tile* tile = nullptr;
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = 0;
    int32_t y1 = 0;
    uint32_t stamp = 0;    // o último carimbo que encostou aqui (LayerSession::MarkAhead)
    bool landed = false;   // os pixels já voltaram: a placa e o ladrilho estão iguais
};

// A memória de vídeo tem um teto único no contexto da placa (`Gpu::Context::MemoryBudgetBytes`):
// a sessão confere a camada + ferramenta + o que a vista já segura contra ele.
// Abaixo disto a cópia de volta aos ladrilhos não compensa abrir a região paralela (medido:
// docs/GPU.md, "Medido na tela de verdade").
inline constexpr int kParallelCopyMinTiles = 128;

[[nodiscard]] inline uint64_t TileKey(int32_t tx, int32_t ty) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 32) | static_cast<uint32_t>(ty);
}

// Uma camada do documento na placa de vídeo enquanto uma ferramenta trabalha nela. É a parte que
// NÃO depende da ferramenta: toda operação pela placa (o carimbo de hoje; liquify, desfoque e
// transformar amanhã) precisa das mesmas cinco coisas, e elas moram aqui uma vez só:
//
//   1. a camada como textura do tamanho da folha, enviada ladrilho a ladrilho conforme o trabalho
//      chega neles (UploadTiles);
//   2. onde desenhar: a própria camada como alvo (BindLayerTarget) e, para o passo que lê e escreve
//      no mesmo lugar, uma cópia do trecho como estava antes (CopyBox);
//   3. o registro de onde a placa ficou à frente da memória (MarkAhead);
//   4. a volta dos pixels aos ladrilhos (Flush), de uma vez, em paralelo;
//   5. a camada residente: mostrar na tela direto da placa enquanto os ladrilhos esperam
//      (BeginResident / PaintResidentOver).
//
// A ferramenta só traz a conta dela: os programas (shaders), os uniformes e as texturas próprias.
// Uma ferramenta nova na placa é uma classe pequena por cima desta, não outra canalização.
class LayerSession {
public:
    LayerSession();
    ~LayerSession();
    LayerSession(const LayerSession&) = delete;
    LayerSession& operator=(const LayerSession&) = delete;

    // Só confere os limites da placa (contexto, thread, textura, teto único de memória) para a
    // camada + `tool_bytes`; vazio = aceita. Serve para AssessStroke antes de Begin.
    [[nodiscard]] QString Validate(const Canvas& canvas, int64_t tool_bytes, int64_t tool_side) const;
    // Começa a trabalhar em `grid` (uma camada de `canvas`). `tool_bytes` é a memória de vídeo que a
    // ferramenta vai pedir além da camada, e `tool_side` o lado da maior textura dela. Devolve ""
    // se a placa aceitou; senão o motivo, e a operação fica no processador.
    [[nodiscard]] QString Begin(const Canvas& canvas, SparseGrid& grid, int64_t tool_bytes, int64_t tool_side);
    // Devolve os pixels pendentes e solta o que é só desta operação. A textura da camada fica para
    // a próxima operação na mesma folha.
    void End();

    // Há uma operação aberta (entre Begin e End)?
    [[nodiscard]] bool InSession() const noexcept { return grid_ != nullptr; }
    // Fora de uma operação: solta a textura da camada, a cópia de trecho e a de um pixel. A
    // próxima operação as cria de novo. Pede o contexto corrente.
    void ReleaseIdle();

    // Liga a sessão ao contexto da placa, sem abrir operação (para preparar programas antes do 1º
    // traço). false = não há placa utilizável ou a chamada vem de outra thread.
    [[nodiscard]] bool Attach();
    [[nodiscard]] bool MakeCurrent();
    [[nodiscard]] Context* GlContext() noexcept { return context_; }
    [[nodiscard]] QOpenGLExtraFunctions* Gl() noexcept { return gl_; }
    [[nodiscard]] int32_t Width() const noexcept { return sheet_w_; }
    [[nodiscard]] int32_t Height() const noexcept { return sheet_h_; }
    [[nodiscard]] GLuint LayerTexture() const noexcept { return layer_.Id(); }

    // Envia os ladrilhos de `box` que ainda não foram nesta sessão (ladrilho que não existe =
    // transparente). Tudo que um passo for LER ou ESCREVER na camada tem de passar por aqui antes.
    void UploadTiles(const Box& box);
    // A camada vira o alvo do desenho, com o visor do tamanho da folha.
    void BindLayerTarget();
    // Garante, antes do primeiro passo, a cópia de trecho com pelo menos `side` de lado (no máximo a
    // folha) e a de um pixel: no meio da operação não há mais o que a placa possa recusar.
    [[nodiscard]] bool ReserveCopies(int64_t side);
    // Copia `box` da camada, como está agora, para o canto de uma textura auxiliar e a devolve
    // (0 = a placa recusou). Para o passo que precisa do destino de antes de pintar.
    [[nodiscard]] GLuint CopyBox(const Box& box);

    // Um pixel da camada como está agora na placa (transparente fora da folha). Espera a placa
    // terminar o que estava desenhando: é para quem precisa de um valor pontual, não de uma área.
    [[nodiscard]] Color32 ReadPixel(int32_t x, int32_t y);

    // A placa pintou `region`: os ladrilhos dela estão atrasados até o próximo Flush.
    void MarkAhead(const TileRegion& region);
    [[nodiscard]] bool HasPending() const noexcept { return !pending_.Empty(); }
    // Fim de um carimbo na camada residente: aproveita para trazer, sem esperar, o que o pincel já
    // deixou para trás. Fora do modo residente não faz nada (os ladrilhos voltam a cada passo).
    void StampDone();
    // Depois do último carimbo: um passo da volta sem espera. Devolve quantos ladrilhos ainda faltam.
    size_t LandStep();
    // Quantos ladrilhos ainda não têm os pixels da placa.
    [[nodiscard]] size_t TilesAway() const noexcept;
    // Os pixels deste ladrilho já estão na memória?
    [[nodiscard]] bool IsTileHome(int32_t tx, int32_t ty) const noexcept;
    // Traz de volta tudo que está à frente e grava nos ladrilhos.
    void Flush();

    // Camada residente (docs/GPU.md, "Camada residente"): a tela passa a ler `layer` direto da
    // placa e os ladrilhos só voltam em Flush/End. false = a placa não pôde mostrá-la.
    bool BeginResident(const Canvas& canvas, const Layer& layer);
    // Compila os programas da camada residente. Pede o contexto corrente (Attach).
    void WarmUpResident();
    [[nodiscard]] bool IsResident() const noexcept { return resident_; }
    void PaintResidentOver(QPainter& painter, const Canvas& canvas, const ViewState& view, QSize logical_size,
                           const QRect& screen_rect);
    void PaintResidentOnSurface(const SurfaceTarget& surface, const Canvas& canvas, const ViewState& view,
                                QSize logical_size, double device_pixel_ratio, const QRect& screen_rect);

    // Memória de vídeo que a sessão segura agora (camada, cópia de trecho e a vista residente).
    [[nodiscard]] uint64_t TextureBytes() const noexcept;

private:
    [[nodiscard]] bool EnsureLayer();
    [[nodiscard]] bool EnsureBoxCopy(int32_t side);
    [[nodiscard]] bool EnsurePixelCopy();

    Context* context_ = nullptr;
    QOpenGLExtraFunctions* gl_ = nullptr;
    SparseGrid* grid_ = nullptr;
    int32_t sheet_w_ = 0;
    int32_t sheet_h_ = 0;
    Texture layer_;
    Framebuffer layer_target_;
    int32_t layer_w_ = 0;
    int32_t layer_h_ = 0;
    std::unordered_set<uint64_t> uploaded_;   // ladrilhos da camada já na placa nesta sessão
    // O que a textura da camada segura de um traço para o outro: o ladrilho (dividido, ver
    // SparseGrid::ShareTiles) que tem os mesmos pixels. Enquanto ele está aqui
    // ninguém escreve nele sem copiar antes, então o mesmo ponteiro quer dizer os mesmos pixels.
    std::unordered_map<uint64_t, TilePtr> held_;
    SparseGrid before_;   // os ladrilhos no começo da operação, divididos: com quem comparar held_
    Texture box_copy_;
    Framebuffer box_target_;
    int32_t box_side_ = 0;
    Texture pixel_copy_;                                   // 1×1, para ReadPixel
    Framebuffer pixel_target_;
    Box pending_;                                          // o que a placa pintou e os ladrilhos ainda não têm
    std::unordered_map<uint64_t, TileRegion> ahead_;
    TileReadback readback_;
    TileLanding landing_;
    uint32_t stamp_ = 0;                                   // carimbos desta operação
    std::vector<const TileRegion*> copy_list_;             // os ladrilhos de uma volta, para a leitura
    bool resident_ = false;
    std::unique_ptr<GpuStrokeView> stroke_view_;
};

} // namespace Gpu
} // namespace Draw

#endif // QT_CONFIG(opengl)
