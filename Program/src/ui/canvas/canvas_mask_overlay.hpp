#pragma once

#include <QImage>
#include <cstdint>
#include <memory>
#include <unordered_map>

class QPainter;

namespace Draw {

class CanvasWidget;
class Tile;

// Jeitos de ver na tela a máscara em que se está pintando.
enum class MaskView : uint8_t {
    Tint,       // vermelho translúcido por cima do desenho, onde a máscara esconde
    OnlyMask    // a máscara no lugar do desenho, em cinza: branco mostra, preto esconde
};

// Estado de vista do canvas (I7: não vai para o arquivo, o histórico, a sala nem a exportação).
struct MaskViewState {
    bool tint_on = true;
    bool only_mask_on = false;

    // Ladrilhos da máscara prontos para a tela; só os visíveis ficam.
    struct CachedTile {
        std::weak_ptr<Tile> source;   // fraco: segurar o ladrilho obrigaria a copiá-lo a cada carimbo
        uint32_t revision = 0;
        QImage image;
    };
    std::unordered_map<uint64_t, CachedTile> tiles;
    int layer_id = 0;
    bool was_shown = false;   // o último quadro mostrou alguma coisa
};

// F25 — a máscara visível no canvas. Só aparece com a camada ativa pintando na máscara: é o aviso de
// onde o pincel está mexendo.
class CanvasMaskOverlay {
public:
    [[nodiscard]] static bool IsOn(const CanvasWidget& widget, MaskView view) noexcept;
    static void SetOn(CanvasWidget& widget, MaskView view, bool on);
    // `painter` já em coordenadas da folha.
    static void Draw(QPainter& painter, CanvasWidget& widget);
    // Trocou a camada ativa ou o alvo do pincel: repinta se a máscara na tela mudou.
    static void OnTargetChanged(CanvasWidget& widget);
};

} // namespace Draw
