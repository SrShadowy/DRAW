#pragma once

#include "linework_model.hpp"
#include <optional>
#include <vector>

namespace Draw {

class Layer;

// Uma mudança em um traço: como ele era (before) e como ficou (after), com a posição na ordem de
// pintura em cada estado. Adição: só after. Remoção: só before. Edição: os dois.
struct LineworkStrokeChange {
    LineworkStrokeId id = kInvalidStrokeId;
    std::optional<LineworkStroke> before;
    size_t before_index = 0;
    std::optional<LineworkStroke> after;
    size_t after_index = 0;
};

// Registro ordenado das mudanças vetoriais de UMA camada dentro de uma transação/passo de histórico.
// O histórico guarda traços, não pixels: desfazer volta o modelo e re-rasteriza a área afetada.
class LineworkChangeLog {
public:
    // Chamar DEPOIS da mutação no modelo.
    void RecordAdd(const LineworkModel& model, LineworkStrokeId id);
    // Chamar com a cópia do traço removido e a posição que ele ocupava.
    void RecordRemove(LineworkStroke removed, size_t index);
    // Chamar DEPOIS de ReplaceStroke, com a cópia de como o traço era.
    void RecordReplace(LineworkStroke before, const LineworkModel& model, LineworkStrokeId id);

    // Junta o registro de uma transação filha (aninhada) ao final deste.
    void Append(LineworkChangeLog&& child);

    // O modelo ainda está como este registro o deixou, e ele cobre todos os traços? (F36a: o toque
    // de seta seguinte pode continuar o mesmo passo.)
    [[nodiscard]] bool LeadsTo(const LineworkModel& model) const noexcept;
    // Emenda com o passo anterior sobre os mesmos traços: o "antes" passa a ser o de lá.
    void ContinueFrom(const LineworkChangeLog& previous);
    // Uma mudança por traço, do primeiro "antes" ao último "depois" (é o que a sala recebe).
    [[nodiscard]] std::vector<LineworkStrokeChange> NetChanges() const;

    // Desfazer: aplica as mudanças ao contrário. Refazer: aplica em ordem. Devolvem a área suja.
    RectI Revert(LineworkModel& model) const;
    RectI Reapply(LineworkModel& model) const;

    [[nodiscard]] bool Empty() const noexcept { return changes_.empty(); }
    [[nodiscard]] size_t ChangeCount() const noexcept { return changes_.size(); }
    [[nodiscard]] size_t Bytes() const noexcept;
    // Leitura das mudancas (Draw Coop: converte o log em operacoes de rede).
    [[nodiscard]] const std::vector<LineworkStrokeChange>& Changes() const noexcept { return changes_; }

private:
    // Mudanças CONSECUTIVAS no mesmo traço (ex.: arrastar um nó) viram uma entrada só. Só a última
    // entrada pode ser fundida: fundir por cima de mudanças em outros traços quebraria os índices.
    [[nodiscard]] LineworkStrokeChange* MergeableLast(LineworkStrokeId id) noexcept;

    std::vector<LineworkStrokeChange> changes_;
};

// Re-rasteriza `dirty` no grid da camada e marca a revisão (sem efeito se não for Linework). `limits`:
// até onde pintar (LineworkPaintLimits, ou só a folha).
void RasterizeLineworkArea(Layer& layer, const RectI& dirty, const RectI& limits);

} // namespace Draw
