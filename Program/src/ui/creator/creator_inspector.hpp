#pragma once

// A coluna da direita: o que está escolhido (zona ou peça) e a Conferência.

#include "creator_model.hpp"
#include <QWidget>

class QScrollArea;
class QVBoxLayout;

namespace Draw::Zones {
class LiveShell;
}

namespace Draw::Creator {

// Um ponto da conferência; `fix` vazio quando só dá para avisar.
struct Finding {
    enum class Level { Note, Warning, Problem };
    Level level = Level::Note;
    QString text;
    QString fix_label;
    std::function<void()> fix;
};
[[nodiscard]] std::vector<Finding> Inspect(Model& model, const Draw::Zones::LiveShell& shell);

class CreatorInspector : public QWidget {
    Q_OBJECT

public:
    CreatorInspector(Model& model, Draw::Zones::LiveShell& shell, QWidget* parent = nullptr);

private:
    void Rebuild();
    void AddZone(QVBoxLayout* column);
    void AddPiece(QVBoxLayout* column);
    void AddFindings(QVBoxLayout* column);

    Model& model_;
    Draw::Zones::LiveShell& shell_;
    QScrollArea* scroll_ = nullptr;
    QWidget* findings_ = nullptr;   // a Conferência, fixa embaixo
    bool pending_ = false;
};

} // namespace Draw::Creator
