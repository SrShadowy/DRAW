#pragma once

#include "../../core/tool_id.hpp"
#include "../../io/user_settings_io.hpp"
#include <QKeySequence>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Draw {

// F12 — catalogo das acoes com atalho editavel. A ordem do enum e so de exibicao: o que vai para o
// disco e a `key` textual de cada acao (ShortcutActionInfo), nunca o valor numerico.
enum class ShortcutCategory : uint8_t {
    Tools,
    Painting,
    File,
    Edit,
    Selection,
    View,
    Layers,
    Filters,
    Application
};

enum class ShortcutAction : uint16_t {
    // Ferramentas (KeymapManager -> ToolPanelWidget::SelectTool)
    ToolPen,
    ToolAirbrush,
    ToolBrush,
    ToolWater,
    ToolMarker,
    ToolEraser,
    ToolBlur,
    ToolSmudge,
    ToolBinaryPen,
    ToolBucket,
    ToolGradient,
    ToolCrop,
    ToolEyedropper,
    ToolSelectRect,
    ToolSelectLasso,
    ToolSelectWand,
    ToolMove,
    ToolHand,
    ToolZoom,
    ToolRotate,
    ToolLineworkPen,
    ToolLineworkEraser,
    ToolLineworkWeight,
    ToolLineworkColor,
    ToolLineworkEdit,
    ToolLineworkPressure,
    ToolLineworkCurve,
    ToolLineworkLine,
    // Pintura (KeymapManager)
    ToggleEraser,
    SwapColors,
    ToggleTransparent,
    // Arquivo (QAction do menu; os 6 primeiros tambem tem o fallback do KeymapManager)
    FileNew,
    FileOpen,
    FileSave,
    FileSaveAs,
    FileExport,
    FileCloseTab,
    FileImport,
    FileQuit,
    // Editar
    EditUndo,
    EditRedo,
    EditCut,
    EditCopy,
    EditPaste,
    EditTransform,
    EditGroup,
    // Selecao
    SelectAll,
    SelectDeselect,
    SelectInvert,
    SelectFill,
    SelectClear,
    SelectCrop,
    // Visualizacao
    ViewZoomIn,
    ViewZoomOut,
    ViewReset,
    ViewFlip,
    ViewResetRotation,
    ViewRotateCw,
    ViewRotateCcw,
    ViewFloatingCanvas,
    ViewGrayscale,
    // Camadas
    LayerNew,
    LayerNewGroup,
    LayerMergeDown,
    LayerDelete,
    LayerColor,
    // Filtros
    FilterBrightnessContrast,
    FilterHueSaturation,
    FilterGaussianBlur,
    // Aplicativo
    AppPreferences,
    AppLogs,

    Count
};

inline constexpr size_t kShortcutActionCount = static_cast<size_t>(ShortcutAction::Count);

struct ShortcutActionInfo {
    ShortcutAction action;
    const char* key;             // id estavel gravado no settings.bin ("tool.pen")
    const char* label;           // texto da UI (Preferencias -> Atalhos)
    ShortcutCategory category;
    // Padroes de fabrica em PortableText ("Ctrl+Shift+S"); nullptr = slot vazio. Recortar/Copiar/
    // Colar usam `standard` (as combinacoes da plataforma, como o menu sempre usou).
    std::array<const char*, kShortcutSlotsPerAction> defaults;
    QKeySequence::StandardKey standard = QKeySequence::UnknownKey;
};

[[nodiscard]] std::span<const ShortcutActionInfo> AllShortcutActions() noexcept;
[[nodiscard]] const ShortcutActionInfo& InfoOf(ShortcutAction action) noexcept;
[[nodiscard]] std::optional<ShortcutAction> ShortcutActionFromKey(std::string_view key) noexcept;
[[nodiscard]] const char* CategoryLabel(ShortcutCategory category) noexcept;
// Ferramenta selecionada pela acao (so para as acoes Tool*).
[[nodiscard]] std::optional<ToolId> ToolOfShortcutAction(ShortcutAction action) noexcept;

} // namespace Draw
