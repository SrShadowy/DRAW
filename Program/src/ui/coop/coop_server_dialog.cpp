#include "coop_server_dialog.hpp"
#include "../../net/coop_room_server.hpp"
#include "../common/ui_text.hpp"
#include "ui_coop_server_dialog.h"

#include <QPushButton>

namespace Draw {

CoopServerDialog::CoopServerDialog(const QUrl& current, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopServerDialog>()) {
    ui_->setupUi(this);
    ui_->editServer->setPlaceholderText(Coop::FormatRoomServer(Coop::RoomServerUrl()));
    if (current != Coop::RoomServerUrl()) {
        ui_->editServer->setText(Coop::FormatRoomServer(current));
    }
    connect(ui_->editServer, &QLineEdit::textChanged, this, &CoopServerDialog::DescribeTyped);
    connect(ui_->buttonDefault, &QPushButton::clicked, ui_->editServer, &QLineEdit::clear);
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    DescribeTyped();
}

CoopServerDialog::~CoopServerDialog() = default;

QString CoopServerDialog::Server() const {
    const auto server = Coop::ParseRoomServer(ui_->editServer->text());
    return !server || *server == Coop::RoomServerUrl() ? QString() : Coop::FormatRoomServer(*server);
}

void CoopServerDialog::DescribeTyped() {
    const bool empty = ui_->editServer->text().trimmed().isEmpty();
    const auto server = Coop::ParseRoomServer(ui_->editServer->text());
    QString note;
    if (empty) {
        note = UiText::tr("Usando o servidor padrão do DRAW.");
    } else if (!server) {
        note = UiText::tr("Endereço inválido. Use algo como salas.exemplo.com ou http://203.0.113.5:10000.");
    } else if (server->scheme() == QStringLiteral("http")) {
        note = UiText::tr("Sem https: ponha senha nas salas, senão o desenho passa sem cifra pela internet.");
    }
    ui_->labelServerNote->setText(note);
    ui_->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(empty || server.has_value());
}

} // namespace Draw
