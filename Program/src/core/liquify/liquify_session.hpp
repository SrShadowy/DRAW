#pragma once

#include "liquify_brush.hpp"
#include "liquify_field.hpp"
#include "liquify_warp.hpp"
#include "../canvas/canvas.hpp"
#include "../history/history_manager.hpp"
#include "../base/ui_text_mark.hpp"
#include <cstddef>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Draw {

inline constexpr char kLiquifyHistoryName[] = DRAW_UI_TEXT("Draw::UiText", "Liquify");
// Quantos gestos a sessão consegue desfazer um a um (guarda o campo de antes de cada um).
inline constexpr size_t kLiquifyGestureUndoLimit = 32;

// Inércia: carimbos depois de soltar com ela em 100% (um por intervalo de ponteiro parado) e o
// quanto cada um pode andar, em fração do raio.
inline constexpr int kLiquifyCoastMaxSteps = 36;
inline constexpr double kLiquifyCoastMaxSpeed = 0.25;
// Borda: a direção da linha é a do último trecho andado, deste comprimento em fração do raio (a mão
// tremendo não vira a linha).
inline constexpr double kLiquifyEdgeTrail = 0.5;

// O que uma sessão aplicada mudou na cor de uma camada: os ladrilhos de antes (nulo = não havia
// ladrilho). É o que a sala do Draw Coop precisa para mandar a mudança (F22d).
struct LiquifyLayerChange {
    int layer_id = 0;
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    std::unordered_map<uint64_t, TilePtr> old_mask_tiles;
};

// F22 — uma sessão de liquify. Abre sobre uma ou mais camadas, guarda o original de cada uma
// (dividindo os ladrilhos, sem copiar pixel) e um campo de deslocamento só, que vale para todas.
// Cada gesto mexe no campo e redesenha a área afetada das camadas a partir do ORIGINAL: a prévia
// são os próprios pixels da camada. Aplicar grava tudo como UM passo de desfazer; cancelar devolve
// o original.
//
// Enquanto a sessão está aberta as camadas mostram a prévia. Quem for mudar o documento por outro
// caminho precisa que a sessão grave o passo dela antes (ver HistoryManager::SetBeforeChangeHook e
// ApplyDetached).
class LiquifySession {
public:
    // A camada aceita liquify: existe, é raster e não está bloqueada (Linework fica de fora).
    [[nodiscard]] static bool Accepts(const Canvas& canvas, const Layer* layer) noexcept;

    // Abre a sessão nas camadas de `layer_ids` que aceitam liquify, com a seleção do momento.
    // Fecha sem gravar a sessão anterior, se houver. false = nenhuma camada serviu.
    // `with_wet` = a umidade (F21h) deforma junto; na sala do Draw Coop ela é do anfitrião e fica
    // como está.
    bool Begin(const Canvas& canvas, const std::vector<int>& layer_ids, bool with_wet = true);
    [[nodiscard]] bool IsActive() const noexcept { return !targets_.empty(); }
    [[nodiscard]] bool InGesture() const noexcept { return in_gesture_; }
    [[nodiscard]] std::vector<int> LayerIds() const;
    [[nodiscard]] size_t GestureCount() const noexcept { return gestures_.size(); }
    [[nodiscard]] const LiquifyField& Field() const noexcept { return field_; }

    // Um gesto: apertar, arrastar (carimbos ao longo do caminho) e soltar. Dwell é o ponteiro
    // parado com o botão apertado (girar, encolher e inflar seguem agindo). Devolvem a área de
    // canvas redesenhada (vazia = nada mudou).
    RectI Press(Canvas& canvas, const LiquifyBrush& brush, Vec2 pos, double pressure);
    RectI Move(Canvas& canvas, const LiquifyBrush& brush, Vec2 pos, double pressure);
    RectI Dwell(Canvas& canvas, const LiquifyBrush& brush, double pressure);
    void Release() noexcept;

    // Inércia, no lugar do Release: o gesto fica aberto e cada CoastStep dá um carimbo mais fraco,
    // seguindo `velocity` (px por passo). Quando IsCoasting vira false, falta só o Release; soltar
    // antes interrompe. false = não há o que seguir. O número de passos é fixo pela opção, então o
    // mesmo gesto dá os mesmos pixels.
    bool StartCoast(const LiquifyBrush& brush, Vec2 velocity, double pressure);
    RectI CoastStep(Canvas& canvas);
    [[nodiscard]] bool IsCoasting() const noexcept { return coast_.left > 0; }

    // Ajustar: a intensidade (0 a 1) de tudo o que a sessão deformou até aqui. Pode ir e voltar sem
    // perda até o próximo gesto, que parte do resultado; conta como um gesto para o desfazer.
    [[nodiscard]] bool CanAdjust() const noexcept {
        return IsActive() && !in_gesture_ && (adjusting_ || !field_.IsZero());
    }
    [[nodiscard]] double AdjustAmount() const noexcept { return adjusting_ ? adjust_amount_ : 1; }
    RectI Adjust(Canvas& canvas, double amount);

    // Volta o campo ao que era antes do último gesto. false = não há gesto para desfazer.
    bool UndoGesture(Canvas& canvas, RectI& out_dirty);
    // Zera o campo: as camadas voltam ao original e a sessão segue aberta.
    RectI RestoreAll(Canvas& canvas);

    // Outro caminho pode ter escrito nestes ladrilhos de uma camada da sessão (na sala do Draw
    // Coop: a edição de outro participante, ou a confirmação de um gesto meu anterior). Onde a
    // camada não mostra mais a prévia, o que está lá passa a ser o original, e a prévia é refeita
    // por cima: nada do que chegou se perde. `layer_id` negativo = qualquer camada da sessão.
    // Devolve a área redesenhada (vazia = ninguém tinha escrito).
    RectI Rebase(Canvas& canvas, int layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles);

    // Grava a sessão como um passo de desfazer e a fecha. false = nada mudou (nada é empilhado).
    // `changes`, se dado, recebe por camada os ladrilhos de cor e de máscara que mudaram.
    bool Apply(Canvas& canvas, HistoryManager& history, std::vector<LiquifyLayerChange>* changes = nullptr);
    // O mesmo, sem ler as camadas: o "depois" é redesenhado do original. Para quando outro caminho
    // já mexeu no documento com a sessão aberta (o aviso do histórico).
    bool ApplyDetached(HistoryManager& history, std::vector<LiquifyLayerChange>* changes = nullptr);
    // Devolve o original às camadas e fecha a sessão. Devolve a área redesenhada.
    RectI Cancel(Canvas& canvas);

    // Campo e campos guardados dos gestos (os originais dividem ladrilhos com as camadas).
    [[nodiscard]] size_t FieldMemoryBytes() const noexcept;

private:
    // Uma camada da sessão, como era ao abrir.
    struct Target {
        int layer_id = 0;
        bool lock_alpha = false;
        bool has_mask = false;
        SparseGrid color;
        SparseGrid mask;
        SparseGrid wet;
    };
    struct Gesture {
        LiquifyField field_before;
        std::unordered_set<uint64_t> tiles;   // ladrilhos que o gesto redesenhou
    };
    // O embalo depois de soltar (liquify_session_after_gesture.cpp).
    struct Coast {
        LiquifyBrush brush;
        Vec2 velocity;
        double pressure = 1;
        int total = 0;
        int left = 0;
    };
    // Os três planos de uma camada, para tratar todos do mesmo jeito.
    enum class Plane { Color, Mask, Wet };

    [[nodiscard]] LiquifyWarpOptions OptionsFor(const Target& target, Plane plane) const noexcept;
    [[nodiscard]] static bool HasPlane(const Target& target, Plane plane) noexcept;
    [[nodiscard]] static const SparseGrid& OriginalOf(const Target& target, Plane plane) noexcept;
    [[nodiscard]] static SparseGrid& LiveOf(Layer& layer, Plane plane) noexcept;

    // Redesenha `area` em todas as camadas e anota os ladrilhos. Devolve a área dentro do canvas.
    RectI RedrawArea(Canvas& canvas, const RectI& area);
    void DrawArea(Canvas& canvas, const RectI& area) const;
    RectI RedrawTiles(Canvas& canvas, const std::unordered_set<uint64_t>& tiles) const;
    void MarkTiles(const RectI& area);
    void PushGesture();
    // Encerra o gesto, a inércia e o ajuste em andamento, sem mexer no campo.
    void EndMotion() noexcept;
    void FollowTrail(const LiquifyBrush& brush, Vec2 delta) noexcept;
    // O `motion` de um carimbo parado: a linha, na Borda.
    [[nodiscard]] Vec2 DirectionFor(const LiquifyBrush& brush) const noexcept {
        return (brush.mode == LiquifyMode::Edge) ? trail_ : Vec2();
    }
    void Close() noexcept;

    bool RebaseTile(Target& target, Plane plane, const Layer& layer, int32_t tx, int32_t ty) const;

    // liquify_session_history.cpp
    bool PushParts(HistoryManager& history, std::vector<HistoryItem> parts,
                   std::vector<LiquifyLayerChange>* changes);
    [[nodiscard]] std::vector<HistoryItem> BuildParts(Canvas* live);
    [[nodiscard]] HistoryItem BuildPart(const Target& target, Layer* live,
                                        const std::vector<uint64_t>& keys) const;
    void AppendPlane(const Target& target, Plane plane, Layer* live, uint64_t key, HistoryItem& item) const;

    std::vector<Target> targets_;
    Selection selection_;
    RectI clip_;
    LiquifyField field_;
    std::unordered_set<uint64_t> touched_;
    std::vector<Gesture> gestures_;
    bool in_gesture_ = false;
    Vec2 last_pos_;
    Vec2 trail_;   // o último trecho andado no gesto (direção da Borda)
    Coast coast_;
    bool adjusting_ = false;   // o último item de gestures_ é o ajuste aberto
    double adjust_amount_ = 1;
};

} // namespace Draw
