#pragma once

#include "../brush/pressure_curve.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace Draw {

// F48 — teclas modificadoras e botões laterais da caneta, configuráveis (pedido de usuário com
// Huion H430P). Modelo puro, sem Qt; o canvas e as Preferências leem daqui.

enum class ModifierKey : uint8_t {
    None = 0,
    Shift,
    Ctrl,
    Alt,
    Space
};
inline constexpr size_t kModifierKeyCount = 5;

// A ordem é a da tabela nas Preferências; o valor numérico vai para o disco (só acrescentar no fim).
enum class ModifierFunction : uint8_t {
    StraightLine = 0,      // pincel: reta do último ponto até o clique
    TempEyedropper,        // qualquer ferramenta: conta-gotas enquanto segura
    Pan,                   // qualquer ferramenta: mão enquanto segura
    DragZoom,              // junto com a tecla da mão: zoom ao arrastar
    DragRotate,            // junto com a tecla da mão: girar a vista ao arrastar
    TransformKeepAspect,   // transformar: manter proporção (e passo de 15° no giro)
    TransformDistort,      // transformar: distorcer o canto ou a borda sozinha
    SelectionAdd,          // seleção: somar
    SelectionSubtract      // seleção: subtrair
};
inline constexpr size_t kModifierFunctionCount = 9;

// Botões laterais: o sistema os entrega como clique direito e clique do meio.
enum class PenButton : uint8_t {
    Lower = 0,   // chega como clique direito
    Upper        // chega como clique do meio
};
inline constexpr size_t kPenButtonCount = 2;

enum class PenButtonAction : uint8_t {
    None = 0,      // não faz nada (e nunca pinta)
    Pan,
    Eyedropper,
    EraserHold,    // alterna a borracha enquanto segura
    DragZoom,
    DragRotate,
    Shortcut,      // dispara um atalho do registro (ex.: Desfazer) ao apertar
    ContextMenu    // abre ao soltar o menu que o clique direito do mouse abre
};
inline constexpr size_t kPenButtonActionCount = 8;

// Teto do id textual do atalho ("edit.undo"); os ids do registro têm menos de 40 caracteres.
inline constexpr size_t kPenShortcutKeyMax = 47;

struct PenButtonBinding {
    PenButtonAction action = PenButtonAction::None;
    std::string shortcut_key;   // só com Shortcut: id estável do ShortcutActionInfo

    bool operator==(const PenButtonBinding&) const = default;
};

// F36c — Ctrl+Alt + arrastar com o pincel: vertical = tamanho, horizontal = densidade. Aqui só o
// sentido de cada eixo; de fábrica subir aumenta o tamanho e ir para a direita aumenta a densidade.
struct BrushDragSettings {
    bool down_grows_size = false;
    bool left_raises_density = false;

    bool operator==(const BrushDragSettings&) const = default;
};

struct InputSettings {
    std::array<ModifierKey, kModifierFunctionCount> modifiers = DefaultModifiers();
    std::array<PenButtonBinding, kPenButtonCount> pen_buttons = DefaultPenButtons();
    BrushDragSettings brush_drag;   // F36c
    // Windows: ler a mesa por WinTab em vez de WM_POINTER ("Windows Ink"). É o caminho que continua
    // entregando pressão com a caixa "Enable Windows Ink" desmarcada no driver. Fora do Windows,
    // a opção é guardada mas não tem efeito.
    bool use_wintab = false;
    // Traço pesado: com o pincel mais lento que a caneta, guardar os movimentos e pintá-los em
    // fatias, para o cursor seguir a caneta e a janela continuar respondendo (o traço aparece um
    // pouco atrasado). Desligada, cada movimento é pintado na hora e a janela espera o traço.
    bool stroke_queue = true;
    // Experimental (prova de conceito): pincelada de pigmento pintada em segundo plano. Uma
    // silhueta mostra o gesto na hora e a tinta exata entra aos poucos; o cursor e a janela não
    // esperam o pincel. De fábrica desligada.
    bool stroke_worker = false;
    // F49: curva de pressão da mesa. Mora aqui para chegar ao canvas junto com o resto da entrada,
    // mas vai num anexo próprio do settings.bin (`user_settings_pressure_io.hpp`), não neste.
    std::vector<CurvePoint> pressure_curve = DefaultPressureCurve();

    // Padrões = comportamento de antes da F48 (o botão direito da caneta, que pintava, abre o menu).
    [[nodiscard]] static constexpr std::array<ModifierKey, kModifierFunctionCount> DefaultModifiers() noexcept {
        return {ModifierKey::Shift, ModifierKey::Alt, ModifierKey::Space, ModifierKey::Ctrl,
                ModifierKey::Shift, ModifierKey::Shift, ModifierKey::Ctrl, ModifierKey::Shift,
                ModifierKey::Ctrl};
    }
    [[nodiscard]] static std::array<PenButtonBinding, kPenButtonCount> DefaultPenButtons() {
        return {PenButtonBinding{PenButtonAction::ContextMenu, {}}, PenButtonBinding{PenButtonAction::Pan, {}}};
    }

    [[nodiscard]] ModifierKey KeyOf(ModifierFunction function) const noexcept {
        return modifiers[static_cast<size_t>(function)];
    }
    [[nodiscard]] const PenButtonBinding& Binding(PenButton button) const noexcept {
        return pen_buttons[static_cast<size_t>(button)];
    }

    bool operator==(const InputSettings&) const = default;
};

// Duas funções brigam pela mesma tecla quando valem ao mesmo tempo: mesmo contexto (pintura,
// navegação, transformar, seleção) ou a mão (vale em toda ferramenta). O conta-gotas temporário
// também vale em toda ferramenta, mas cede ao transformar e à seleção (lá a função da ferramenta
// vence), então só briga com a mão e a reta. Zoom/girar ao arrastar só existem com a tecla da mão:
// só brigam entre si e com ela. Devolve a função que já usa `key`, se houver.
[[nodiscard]] std::optional<ModifierFunction> FindModifierConflict(
    const InputSettings& settings, ModifierFunction function, ModifierKey key) noexcept;

// Espaço só faz sentido como tecla da mão (é um botão, não um modificador do evento).
[[nodiscard]] bool ModifierKeyAllowed(ModifierFunction function, ModifierKey key) noexcept;

// Tabela válida: toda tecla permitida e nenhum conflito.
[[nodiscard]] bool IsValidInputSettings(const InputSettings& settings) noexcept;

// Anexo no FIM do settings.bin (depois do de atualização, F37). Leitor antigo ignora bytes extras;
// arquivo sem o anexo lê o padrão.
inline constexpr char kInputChunkMagic[8] = {'D', 'R', 'A', 'W', 'I', 'N', 'P', '1'};
// v2 (F36c) = o registro v1 seguido dos sentidos do arraste do pincel e das opções gerais (WinTab).
// v1 ainda é lido.
inline constexpr uint32_t kInputChunkVersion = 2;

class UserSettingsInputIO {
public:
    // Escreve o anexo (nada, se for o padrão).
    static void Write(std::ostream& out, const InputSettings& settings);
    // false = ausente, de outro tipo, corrompido ou inválido (`out` fica como estava).
    static bool Read(const uint8_t* data, size_t size, InputSettings& out);
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
