#pragma once

#include <QString>
#include <QWidget>
#include <functional>
#include <optional>
#include <set>
#include <vector>

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace Draw {

class CanvasWidget;

// Painel de histórico: os passos do documento aberto, do mais antigo ao mais novo, com os desfeitos
// apagados no fim. Clicar num passo leva o documento até ele (desfaz ou refaz o que for preciso).
// Passos iguais seguidos viram uma linha só com a contagem, que abre para mostrar cada um. Numa sala
// do Draw Coop mostra só os passos de quem usa o programa: são os que ele pode desfazer.
class HistoryPanelWidget : public QWidget {
    Q_OBJECT

public:
    struct Step {
        QString name;
        int layer_id = -1;   // -1 = sem camada (documento, seleção, várias camadas)
        [[nodiscard]] bool operator==(const Step&) const = default;
    };
    struct Steps {
        std::vector<Step> done;     // do mais antigo ao mais novo
        std::vector<Step> undone;   // na ordem de refazer (o primeiro é o próximo)
        bool old_steps_dropped = false;
        bool in_room = false;
        [[nodiscard]] bool operator==(const Steps&) const = default;
    };
    // Passos da sala; nullopt = o documento aberto não é o de uma sala (vale o histórico local).
    using RoomSource = std::function<std::optional<Steps>()>;

    explicit HistoryPanelWidget(CanvasWidget& canvas, QWidget* parent = nullptr);

    void SetRoomSource(RoomSource source);
    // Relê os passos na volta do laço de eventos (vários avisos seguidos viram uma releitura). Com o
    // painel escondido não faz nada: ele se atualiza ao aparecer.
    void ScheduleRefresh();
    void Refresh();

    [[nodiscard]] const Steps& ShownSteps() const noexcept { return shown_; }
    [[nodiscard]] QTreeWidget* List() const noexcept { return list_; }

protected:
    void showEvent(QShowEvent* event) override;

private:
    [[nodiscard]] Steps ReadSteps() const;
    void Rebuild();
    // Acrescenta as linhas de `steps`; `first_target` = quantos passos ficam feitos ao clicar no 1º.
    void AddRows(const std::vector<Step>& steps, int first_target, bool undone);
    QTreeWidgetItem* MakeRow(const QString& text, int target, bool undone);
    [[nodiscard]] QString RowText(const Step& step) const;
    void OnRowClicked(QTreeWidgetItem* item);

    CanvasWidget& canvas_;
    RoomSource room_source_;
    QTreeWidget* list_ = nullptr;
    QLabel* summary_ = nullptr;
    QPushButton* undo_ = nullptr;
    QPushButton* redo_ = nullptr;
    Steps shown_;
    std::vector<QString> shown_layers_;   // nomes das camadas usados nas linhas (renomear refaz)
    std::set<int> expanded_;              // grupos abertos, pelo alvo do primeiro passo
    bool refresh_pending_ = false;
    bool built_ = false;
};

} // namespace Draw
