#pragma once

#include "../../net/coop_room_probe.hpp"
#include "coop_server_list.hpp"

#include <QDialog>
#include <QString>
#include <QUrl>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class QButtonGroup;
class QFrame;
class QLabel;

namespace Ui {
class CoopServerDialog;
}

namespace Draw {

// Escolher o servidor das salas online: o do DRAW ou um dos que a pessoa guardou. A lista muda e é
// salva na hora; o servidor em uso só muda em "Usar este servidor" (ou se ele for tirado da lista).
// Formulários em coop_server_dialog.ui e coop_server_row.ui.
class CoopServerDialog final : public QDialog {
    Q_OBJECT
public:
    explicit CoopServerDialog(const QUrl& in_use, QWidget* parent = nullptr,
                              const QString& list_path = CoopServerList::DefaultPath());
    ~CoopServerDialog() override;

    // Vale depois de fechar, por qualquer botão.
    [[nodiscard]] const QUrl& InUse() const noexcept { return in_use_; }
    [[nodiscard]] const CoopServerList& Servers() const noexcept { return list_; }

    // O botão "Abrir uma lista", já com o arquivo escolhido.
    void ImportFile(const QString& path);

protected:
    void accept() override;
    void showEvent(QShowEvent* event) override;

private:
    struct Snapshot {
        std::vector<CoopServerEntry> entries;
        QUrl selected;
        QUrl in_use;
    };

    void FillRows();
    void AddRow(const QString& name, const QUrl& url, bool removable);
    void ShowState(const QUrl& url);
    void MeasureAll();
    void OpenAdd(bool open);
    void DescribeNewAddress();
    void ConfirmAdd();
    // Pergunta ao servidor quem ele é antes de adicionar. Sem resposta boa, dá para adicionar assim mesmo.
    void CheckNewServer(const QUrl& url);
    void ShowCheck();
    void NoteAdd(const QString& text, const char* role);
    void AddServer(const QUrl& url);
    void Remove(const QUrl& url);
    void Undo();
    void ChooseListFile();
    void SaveList();
    void Say(const QString& text, std::optional<Snapshot> undo = std::nullopt);

    std::unique_ptr<Ui::CoopServerDialog> ui_;
    CoopServerList list_;
    QUrl in_use_;
    QUrl selected_;
    std::optional<Snapshot> undo_;
    std::optional<QUrl> checking_;   // o endereço novo que está sendo verificado
    Coop::RoomServerProbe probe_;
    QButtonGroup* group_ = nullptr;
    std::vector<QFrame*> rows_;
    std::map<QUrl, QLabel*> state_labels_;
};

} // namespace Draw
