#pragma once

// F34e — a barra da esquerda é UMA lista: ferramentas fixas (por categoria) e atalhos de pincel
// (favoritos da F34c), na ordem em que aparecem e reordenáveis arrastando para cima/baixo. A
// categoria é gravada pelo id estável (`ToolCategoryStorageId`), nunca pelo índice (I1); o atalho
// guarda o id do preset. Só interface e preferências: não muda pixels nem o coop.
#include "../../core/base/tool_category.hpp"

#include <QString>
#include <optional>
#include <vector>

class QMimeData;

namespace Draw {

// Botão fixo da faixa: categoria, ferramenta padrão e dica. A ordem desta tabela é a de fábrica.
struct StripFixedTool {
    ToolCategory category;
    ToolId tool;
    const char* tooltip;
};

inline constexpr StripFixedTool kStripFixedTools[] = {
    {ToolCategory::Navigation, ToolId::Hand, "Navegação / Pan [Espaço]"},
    {ToolCategory::Move, ToolId::Move, "Mover Camada [V]"},
    {ToolCategory::Selection, ToolId::SelectRect, "Seleção [M / W]"},
    {ToolCategory::Eyedropper, ToolId::Eyedropper, "Conta-gotas [I]"},
    {ToolCategory::Pen, ToolId::Pen, "Caneta / Tinta [P]"},
    {ToolCategory::Pencil, ToolId::Marker, "Lápis / Marcador"},
    {ToolCategory::Brush, ToolId::Brush, "Pincel / Pintura [B]"},
    {ToolCategory::Airbrush, ToolId::Airbrush, "Aerógrafo [A]"},
    {ToolCategory::Blend, ToolId::Smudge, "Mistura / Borrão [J]"},
    {ToolCategory::Eraser, ToolId::Eraser, "Borracha [E]"},
    {ToolCategory::Fill, ToolId::Bucket, "Balde / Preenchimento [G]"},
    {ToolCategory::Linework, ToolId::LineworkPen, "Linework (vetorial)"},
    {ToolCategory::Guide, ToolId::Ruler, "Régua / Guias de perspectiva"},
    {ToolCategory::Deform, ToolId::Liquify, "Liquify (deformar com o pincel)"},
};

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
