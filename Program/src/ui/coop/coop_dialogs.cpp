#include "coop_dialogs.hpp"
#include "../../net/coop_address.hpp"
#include "../../net/coop_protocol.hpp"
#include "../common/ui_text.hpp"
#include "ui_coop_invite_dialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QPushButton>
#include <QStringList>

namespace Draw {

namespace {

// A janela de coop_invite_dialog.ui, igual para o convite e para os endereços. `copied`: o que o botão copia.
void FillInviteDialog(QDialog& dialog, const QString& shown, const QString& copied) {
    Ui::CoopInviteDialog ui;
    ui.setupUi(&dialog);
    ui.labelInvite->setText(shown);
    QObject::connect(ui.buttonCopy, &QPushButton::clicked, &dialog,
                     [copied]() { QApplication::clipboard()->setText(copied); });
    QObject::connect(ui.buttonClose, &QPushButton::clicked, &dialog, &QDialog::accept);
}

void SetInviteTexts(const QDialog& dialog, const QString& intro, const QString& note) {
    dialog.findChild<QLabel*>("labelIntro")->setText(intro);
    dialog.findChild<QLabel*>("labelNote")->setText(note);
}

} // namespace

QString TruncateUtf8(QString text, size_t max_bytes) {
    while (text.toUtf8().size() > static_cast<qsizetype>(max_bytes)) {
        text.chop(1);
    }
    return text;
}

QString RoomFirewallNote() {
    return UiText::tr("No Windows, permita o DRAW quando o Firewall perguntar, senão ninguém consegue entrar.");
}

QColor CoopPeerQColor(uint32_t rgba) {
    constexpr int kChannelShift = 8;
    constexpr uint32_t kChannelMask = 0xFFu;
    return QColor(static_cast<int>((rgba >> (3 * kChannelShift)) & kChannelMask),
                  static_cast<int>((rgba >> (2 * kChannelShift)) & kChannelMask),
                  static_cast<int>((rgba >> kChannelShift) & kChannelMask));
}

QString DefaultCoopNick() {
    QString nick = qEnvironmentVariable("USER");
    if (nick.isEmpty()) {
        nick = qEnvironmentVariable("USERNAME");
    }
    if (nick.isEmpty()) {
        nick = UiText::tr("Artista");
    }
    return TruncateUtf8(nick, Coop::kMaxNickBytes);
}

QString DescribeRoomAddresses(uint16_t port) {
    QStringList lines;
    for (const Coop::LocalAddress& addr : Coop::DetectLocalAddresses()) {
        lines << QString("%1   —   %2").arg(Coop::FormatHostPort(addr.ip, port), addr.label);
    }
    if (lines.isEmpty()) {
        return UiText::tr("Nenhuma rede encontrada. Conecte-se à rede local ou a uma VPN (Tailscale, ZeroTier...).");
    }
    return lines.join('\n');
}

void ShowRoomAddressesDialog(QWidget* parent, uint16_t port) {
    const auto addresses = Coop::DetectLocalAddresses();
    QDialog dialog(parent);
    FillInviteDialog(dialog, DescribeRoomAddresses(port),
                     addresses.empty() ? QString() : Coop::FormatHostPort(addresses.front().ip, port));
    dialog.setWindowTitle(UiText::tr("Endereços da sala"));
    SetInviteTexts(dialog, UiText::tr("Passe um destes endereços para os amigos (use o da mesma rede/VPN):"),
                   RoomFirewallNote());
    auto* copy = dialog.findChild<QPushButton*>("buttonCopy");
    copy->setText(UiText::tr("Copiar o primeiro"));
    copy->setEnabled(!addresses.empty());
    dialog.exec();
}

void ShowRoomInviteDialog(QWidget* parent, const QString& invite) {
    auto* dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("CoopInviteDialog");
    FillInviteDialog(*dialog, invite, invite);
    SetInviteTexts(*dialog, UiText::tr("A sala está no ar. Mande este convite para os amigos:"),
                   UiText::tr("Eles entram por Conexão → Entrar em sala, na aba Convite ou IP."));
    dialog->show();
}

} // namespace Draw
