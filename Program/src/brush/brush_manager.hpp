#pragma once

#include "brush_preset.hpp"
#include <string>
#include <vector>

namespace Draw {

class BrushManager {
public:
    BrushManager();
    ~BrushManager() = default;

    [[nodiscard]] static BrushManager& Instance();

    static void SetConfigDirectory(const std::string& dir_path);
    // Pasta dos presets (brushes/, antes draw_brushes.json); pontas importadas antigas em <pasta>/tips.
    [[nodiscard]] static std::string ConfigDirectory();

    [[nodiscard]] const std::vector<BrushPreset>& Presets() const noexcept { return presets_; }
    [[nodiscard]] size_t PresetCount() const noexcept { return presets_.size(); }
    [[nodiscard]] const BrushPreset* GetPreset(size_t index) const noexcept;
    [[nodiscard]] BrushPreset* GetPreset(size_t index) noexcept;

    size_t AddPreset(const BrushPreset& preset);
    // Acrescenta vários de uma vez (importar .abr) e grava o JSON uma vez só.
    void AddPresets(const std::vector<BrushPreset>& presets);
    size_t DuplicatePreset(size_t index);
    bool RemovePreset(size_t index);
    bool UpdatePreset(size_t index, const BrushPreset& preset);
    // F34a: reordena um preset. `to` é o índice da célula de destino na ordem atual; `before`
    // escolhe o lado. Índices são posições de exibição, não identidade (I1 continua no `id`).
    bool MovePreset(size_t from, size_t to, bool before);

    // Pincel embutido que o usuário alterou; `Restore` volta ao de fábrica e grava. Definidos em
    // io/brush_manager_disk.cpp, junto da gravação dos alterados.
    [[nodiscard]] bool IsEditedBuiltin(size_t index) const;
    bool RestoreBuiltin(size_t index);
    // Pincéis de fábrica excluídos: continuam fora ao reabrir, até `RestoreRemovedBuiltins`.
    [[nodiscard]] size_t RemovedBuiltinCount() const;
    void RestoreRemovedBuiltins();

    // Sem caminho: o armazenamento por pincel (F21i, <config>/brushes, com migração do JSON antigo).
    // Com caminho: um JSON com todos os customizados (o formato de antes; testes e exportação).
    // Definidos em io/brush_manager_disk.cpp (a seta é io -> brush, nunca o contrário).
    void SaveToDisk(const std::string& file_path = "") const;
    void LoadFromDisk(const std::string& file_path = "");

private:
    std::vector<BrushPreset> presets_;
    void InitDefaults();
};

} // namespace Draw
