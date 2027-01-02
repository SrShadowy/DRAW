#pragma once

#include "../../core/base/tool_id.hpp"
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
    ToolSelectPen,
    ToolSelectEraser,
    ToolRuler,
    ToolLiquify,   // F22
    ToolShape,     // F54
    // Pintura (KeymapManager)
    ToggleEraser,
    SwapColors,
    ToggleTransparent,
    ToggleGuide,   // F41c/F41d: liga/desliga a régua ou a perspectiva do traço
    ToggleSymmetry,   // F41e: liga/desliga a simetria do traço
    // F43e: ajuste da cor ativa pelo teclado (sem tecla de fábrica; ver ColorStepOfShortcutAction)
    ColorHueDown,
    ColorHueUp,
    ColorSaturationDown,
    ColorSaturationUp,
    ColorValueDown,
    ColorValueUp,
    BrushSizeDown,
    BrushSizeUp,
    BrushDensityDown,
    BrushDensityUp,
    BrushHardnessDown,
    BrushHardnessUp,
    // Densidade fixa pelas teclas numéricas (1 = 10% ... 0 = 100%, como a opacidade do Photoshop)
    BrushDensity10,
    BrushDensity20,
    BrushDensity30,
    BrushDensity40,
    BrushDensity50,
    BrushDensity60,
    BrushDensity70,
    BrushDensity80,
    BrushDensity90,
    BrushDensity100,
    // Favoritos da barra pela posição, sem tecla de fábrica (F34)
    Favorite1,
    Favorite2,
    Favorite3,
    Favorite4,
    Favorite5,
    Favorite6,
    Favorite7,
    Favorite8,
    Favorite9,
    Favorite10,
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
    // Ajuste fino pelas setas (transformação, Mover Camada e contorno da seleção)
    NudgeLeft,
    NudgeRight,
    NudgeUp,
    NudgeDown,
    NudgeLeftLarge,
    NudgeRightLarge,
    NudgeUpLarge,
    NudgeDownLarge,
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
    ViewMaskTint,   // F25
    ViewMaskOnly,   // F25
    ViewRulers,     // F41h
    ViewSheetGuides,
    ViewPerfMonitor,   // F12: HUD de diagnóstico (antes F3/F9 fixos no canvas)
    ViewClassicInterface,   // F67: volta à Clássico nas interfaces por zonas
    // Camadas
    LayerNew,
    LayerNewGroup,
    LayerMergeDown,
    LayerMergeVisible,   // F52
    LayerFlatten,        // F52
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

// Passo de ajuste fino das setas, em px: 1 sem Shift e 10 com Shift, como no Photoshop.
inline constexpr int kNudgeStepPx = 1;
inline constexpr int kNudgeLargeStepPx = 10;

struct NudgeDelta {
    int dx = 0;
    int dy = 0;
};

// Deslocamento das acoes Nudge* (nullopt para as demais).
[[nodiscard]] std::optional<NudgeDelta> NudgeOfShortcutAction(ShortcutAction action) noexcept;
// F43e — passo das ações Color*: quanto a matiz (graus), a saturação e o brilho (0 a 1) andam a
// cada toque (nullopt para as demais). Só um dos três é diferente de zero.
inline constexpr double kColorKeyHueStepDeg = 5;
inline constexpr double kColorKeyStepPercent = 5;

struct ColorStep {
    double hue_deg = 0;
    double saturation = 0;
    double value = 0;
};

[[nodiscard]] std::optional<ColorStep> ColorStepOfShortcutAction(ShortcutAction action) noexcept;
// Densidade das acoes BrushDensity10..100 em [0.1, 1] (nullopt para as demais).
[[nodiscard]] std::optional<double> DensityOfShortcutAction(ShortcutAction action) noexcept;
// Posição (0 = primeiro) do favorito das ações Favorite1..Favorite10, e o caminho de volta (nullopt
// para as demais ações e para os favoritos depois do décimo).
[[nodiscard]] std::optional<size_t> FavoriteOfShortcutAction(ShortcutAction action) noexcept;
[[nodiscard]] std::optional<ShortcutAction> ShortcutActionOfFavorite(size_t position) noexcept;
// A ação só muda ferramenta, pincel, cor ou vista: não lê nem altera o documento, e por isso não precisa
// esperar uma pincelada pendente. Ação nova que mexa no documento não entra aqui.
[[nodiscard]] bool LeavesDocumentAlone(ShortcutAction action) noexcept;

} // namespace Draw
