#pragma once

#include "../../brush/brush_tip.hpp"
#include "brush_selection_source.hpp"
#include <QWidget>
#include <memory>
#include <string>
#include <vector>

namespace Ui {
class BrushMaskPanel;
}

namespace Draw {

class BrushMaskEditor;

// F21d — aba "Ponta" ou "Textura" do editor de pincel (layout em brush_mask_panel.ui): ferramentas
// de pintura da máscara, nova, importar, inverter, limpar e remover.
class BrushMaskPanel : public QWidget {
    Q_OBJECT

public:
    enum class Kind { Tip, Texture };

    explicit BrushMaskPanel(QWidget* parent = nullptr);
    ~BrushMaskPanel() override;

    void SetKind(Kind kind);
    // Mostra a máscara do pincel (nula = sem ponta própria / sem textura) e, na ponta, os quadros da
    // ponta animada (2 ou mais; o 1º é a própria ponta). Não conta como edição.
    void Load(const std::shared_ptr<BrushTip>& tip, const std::vector<std::shared_ptr<BrushTip>>& frames = {});
    // O 1º quadro como BrushTip (nulo se não houver). `IsEdited` = mudou desde o Load.
    [[nodiscard]] std::shared_ptr<BrushTip> CurrentTip(const std::string& name) const;
    // Todos os quadros, se houver 2 ou mais (senão vazio: ponta de um quadro só).
    [[nodiscard]] std::vector<std::shared_ptr<BrushTip>> CurrentFrames(const std::string& name) const;
    [[nodiscard]] int FrameCount() const noexcept { return static_cast<int>(frames_.size()); }
    void SelectFrame(int index);
    // Troca a máscara inteira (textura gerada da receita): conta como edição e emite maskChanged.
    void ReplaceMask(const std::shared_ptr<BrushTip>& tip);
    // Troca todos os quadros (ponta gerada com N quadros): conta como edição e emite maskChanged.
    void ReplaceFrames(const std::vector<std::shared_ptr<BrushTip>>& tips);
    [[nodiscard]] bool IsEdited() const noexcept { return edited_; }
    [[nodiscard]] BrushMaskEditor* Editor() const;
    // F21d: de onde vem "Da seleção". Vazio = botão desabilitado.
    void SetSelectionSource(BrushSelectionSource source);

signals:
    // Máscara mudou (pintura, nova, importada, invertida, limpa ou removida).
    void maskChanged();

private:
    void ApplyBrush();
    void OnNew();
    void OnImport();
    void OnRemove();
    void MarkEdited();
    void UpdateInfo();
    // Quadros: o editor mostra frames_[current_]; cada pintura volta para ele.
    void StoreEditorFrame();
    void ShowFrame(int index);
    void RefreshFrameList();
    void OnFrameAdd();
    void OnFrameDuplicate();
    void OnFrameImport();
    void OnFrameRemove();
    void OnFromSelection();

    struct Frame {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> mask;
    };

    std::unique_ptr<Ui::BrushMaskPanel> ui_;
    std::vector<Frame> frames_;
    int current_ = 0;
    Kind kind_ = Kind::Tip;
    bool edited_ = false;
    BrushSelectionSource selection_source_;   // F21d
};

} // namespace Draw
