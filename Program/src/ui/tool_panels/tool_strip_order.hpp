#pragma once

// F34e — a barra da esquerda é UMA lista: ferramentas fixas (por categoria) e atalhos de pincel
// (favoritos da F34c), na ordem em que aparecem e reordenáveis arrastando para cima/baixo. A
// categoria é gravada pelo id estável (`ToolCategoryStorageId`), nunca pelo índice (I1); o atalho
// guarda o id do preset. Só interface e preferências: não muda pixels nem o coop.
#include "../../core/base/tool_category.hpp"
#include "../shortcuts/shortcut_actions.hpp"
#include "../common/ui_text.hpp"

#include <QString>
#include <array>
#include <optional>
#include <vector>

class QMimeData;

namespace Draw {

class ShortcutRegistry;

// Quantas ações podem dar teclas para a dica de uma ferramenta fixa.
inline constexpr size_t kMaxFixedToolShortcutHints = 3;

// Botão fixo da faixa: categoria, ferramenta padrão, descrição da dica e as ações cujas teclas
// atuais aparecem nela (F12). A ordem desta tabela é a de fábrica. As vagas sem ação ficam vazias
// (nullopt), não no valor 0 do enum.
struct StripFixedTool {
    ToolCategory category;
    ToolId tool;
    const char* tooltip;
    std::array<std::optional<ShortcutAction>, kMaxFixedToolShortcutHints> shortcut_hints;
};

inline constexpr StripFixedTool kStripFixedTools[] = {
    {ToolCategory::Navigation, ToolId::Hand, QT_TRANSLATE_NOOP("Draw::UiText", "Navegação / Pan (Espaço)"),
     {ShortcutAction::ToolHand}},
    {ToolCategory::Move, ToolId::Move, QT_TRANSLATE_NOOP("Draw::UiText", "Mover Camada"), {ShortcutAction::ToolMove}},
    {ToolCategory::Selection, ToolId::SelectRect, QT_TRANSLATE_NOOP("Draw::UiText", "Seleção"),
     {ShortcutAction::ToolSelectRect, ShortcutAction::ToolSelectLasso,
      ShortcutAction::ToolSelectWand}},
    {ToolCategory::Eyedropper, ToolId::Eyedropper, QT_TRANSLATE_NOOP("Draw::UiText", "Conta-gotas"),
     {ShortcutAction::ToolEyedropper}},
    {ToolCategory::Pen, ToolId::Pen, QT_TRANSLATE_NOOP("Draw::UiText", "Caneta / Tinta"), {ShortcutAction::ToolPen}},
    {ToolCategory::Pencil, ToolId::Marker, QT_TRANSLATE_NOOP("Draw::UiText", "Lápis / Marcador"), {ShortcutAction::ToolMarker}},
    {ToolCategory::Brush, ToolId::Brush, QT_TRANSLATE_NOOP("Draw::UiText", "Pincel / Pintura"), {ShortcutAction::ToolBrush}},
    {ToolCategory::Airbrush, ToolId::Airbrush, QT_TRANSLATE_NOOP("Draw::UiText", "Aerógrafo"), {ShortcutAction::ToolAirbrush}},
    {ToolCategory::Blend, ToolId::Smudge, QT_TRANSLATE_NOOP("Draw::UiText", "Mistura / Borrão"), {ShortcutAction::ToolSmudge}},
    {ToolCategory::Eraser, ToolId::Eraser, QT_TRANSLATE_NOOP("Draw::UiText", "Borracha"),
     {ShortcutAction::ToolEraser, ShortcutAction::ToggleEraser}},
    {ToolCategory::Fill, ToolId::Bucket, QT_TRANSLATE_NOOP("Draw::UiText", "Balde / Preenchimento"), {ShortcutAction::ToolBucket}},
    {ToolCategory::Linework, ToolId::LineworkPen, QT_TRANSLATE_NOOP("Draw::UiText", "Linework (vetorial)"),
     {ShortcutAction::ToolLineworkPen}},
    {ToolCategory::Guide, ToolId::Ruler, QT_TRANSLATE_NOOP("Draw::UiText", "Régua / Guias de perspectiva"),
     {ShortcutAction::ToolRuler}},
    {ToolCategory::Deform, ToolId::Liquify, QT_TRANSLATE_NOOP("Draw::UiText", "Liquify (deformar com o pincel)"),
     {ShortcutAction::ToolLiquify}},
    {ToolCategory::Shape, ToolId::Shape, QT_TRANSLATE_NOOP("Draw::UiText", "Formas (linha, retângulo, elipse)"), {ShortcutAction::ToolShape}},
};

// Dica completa: descrição + teclas ativas das ações acima, no idioma do teclado do usuário.
// registry nulo = teclas de fábrica (widget isolado, antes de StartMain ligar o registry).
[[nodiscard]] QString FixedToolTooltip(const StripFixedTool& tool,
                                       const ShortcutRegistry* registry);

// Um item da lista: ferramenta fixa (categoria) OU atalho de pincel (id do preset).
struct ToolStripEntry {
    bool is_favorite = false;
    ToolCategory category = ToolCategory::Brush;   // quando fixa
    QString preset_id;                             // quando favorita

    bool operator==(const ToolStripEntry&) const = default;
};

[[nodiscard]] bool IsStripFixedCategory(ToolCategory cat) noexcept;

// Ordem de fábrica: só as ferramentas fixas, na ordem da tabela (o comportamento de antes da F34e).
[[nodiscard]] std::vector<ToolStripEntry> DefaultToolStripEntries();

// Conserta uma lista vinda do disco ou da UI: fixas conhecidas sem repetição, favoritas sem
// repetição (no máximo kMaxFavoritePresets), e as fixas que faltarem entram no fim pela ordem de
// fábrica. Idempotente.
[[nodiscard]] std::vector<ToolStripEntry> NormalizeToolStripEntries(
    const std::vector<ToolStripEntry>& entries);

// Ids dos favoritos na ordem em que aparecem (o chunk DRAWFAV1 da F34c).
[[nodiscard]] std::vector<QString> FavoriteIdsFromEntries(
    const std::vector<ToolStripEntry>& entries);

// Compatibilidade com a F34c (que não tinha ordem unificada): os favoritos entram depois das fixas.
[[nodiscard]] std::vector<ToolStripEntry> EntriesWithFavorites(
    const std::vector<QString>& favorite_ids);

// Arraste de um item da própria barra (fixo ou atalho). O MIME do preset da paleta continua
// sendo o da F34a; este marcador distingue "mover na barra" de "soltar um pincel da paleta".
inline constexpr char kToolStripEntryMime[] = "application/x-draw-tool-strip-entry";

[[nodiscard]] QMimeData* MakeToolStripEntryMime(const ToolStripEntry& entry);
[[nodiscard]] std::optional<ToolStripEntry> ToolStripEntryFromMime(const QMimeData* mime);

} // namespace Draw
