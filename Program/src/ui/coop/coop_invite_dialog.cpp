#include "coop_invite_dialog.hpp"
#include "../../net/coop_address.hpp"
#include "../../net/coop_room_server.hpp"
#include "../common/ui_text.hpp"
#include "../theme/project/coop_theme.hpp"
#include "ui_coop_address_row.h"
#include "ui_coop_invite_dialog.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QTimer>

namespace Draw {

namespace {

constexpr int kCopiedMs = 2000;

// Um endereço comprido não tem espaço onde quebrar: a linha pode virar depois de cada ponto ou traço.
QString Breakable(QString address) {
    const QString zero_width_space(QChar(0x200B));
    return address.replace('.', '.' + zero_width_space).replace('-', '-' + zero_width_space);
}

QString WhoUses(const Coop::LocalAddress& address) {
    switch (address.kind) {
        case Coop::NetworkKind::Tailscale:
        case Coop::NetworkKind::ZeroTier:
        case Coop::NetworkKind::RadminVpn:
        case Coop::NetworkKind::Hamachi:
            return UiText::tr("Para quem está no seu %1").arg(address.label);
        case Coop::NetworkKind::LocalNetwork:
            return UiText::tr("Para quem está na mesma casa");
        case Coop::NetworkKind::Other:
            return UiText::tr("Para quem está na rede %1").arg(address.label);
        case Coop::NetworkKind::VirtualAdapter:
            return UiText::tr("%1: só deste computador, quase nunca serve").arg(address.label);
    }
    return address.label;
}

} // namespace

void CopyWithFeedback(QPushButton& button, const QString& text, const QString& done) {
    QGuiApplication::clipboard()->setText(text);
    if (button.text() == done) {
        return;   // ainda mostrando o clique anterior
    }
    const QString before = button.text();
    button.setMinimumWidth(button.width());   // o botão não encolhe com o texto curto
    button.setText(done);
    QTimer::singleShot(kCopiedMs, &button, [&button, before]() { button.setText(before); });
}

CoopInviteDialog::CoopInviteDialog(const CoopInvitation& invitation, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopInviteDialog>()) {
    ui_->setupUi(this);
    ThemeProject::CoopTheme::Apply(this);
    setAttribute(Qt::WA_DeleteOnClose);
    const bool online = !invitation.room_id.isEmpty();
    ui_->boxOnline->setVisible(online);
    ui_->boxLan->setVisible(!online);
    ui_->labelPasswordNote->setVisible(invitation.has_password);
    if (online) {
        ShowOnline(invitation);
    } else {
        ShowAddresses(invitation.port);
    }
    connect(ui_->buttonStart, &QPushButton::clicked, this, &QDialog::accept);
    connect(ui_->buttonClose, &QPushButton::clicked, this, &CoopInviteDialog::CloseRoomRequested);
}

CoopInviteDialog::~CoopInviteDialog() = default;

void CoopInviteDialog::ShowOnline(const CoopInvitation& invitation) {
    const QUrl standard = Coop::RoomServerUrl();
    const QString invite = Coop::FormatInvite(invitation.room_id, invitation.room_server);
    const QString message = UiText::tr("Vem desenhar comigo no DRAW! Abra Conexão → Desenhar junto e cole este convite: %1");
    ui_->labelIntro->setText(UiText::tr("Mande o convite. É só colar no DRAW para entrar."));
    ui_->labelInvite->setText(Coop::FormatInvite(invitation.room_id, standard));   // o código, sempre do mesmo tamanho
    ui_->boxServer->setVisible(invitation.room_server != standard);
    ui_->labelServer->setText(Breakable(Coop::FormatRoomServer(invitation.room_server)));
    ui_->labelMessage->setText(message.arg(Breakable(invite)));
    connect(ui_->buttonCopy, &QPushButton::clicked, this,
            [this, invite]() { CopyWithFeedback(*ui_->buttonCopy, invite, UiText::tr("Copiado")); });
    connect(ui_->buttonCopyMessage, &QPushButton::clicked, this, [this, text = message.arg(invite)]() {
        CopyWithFeedback(*ui_->buttonCopyMessage, text, UiText::tr("Copiada", "mensagem"));
    });
}

void CoopInviteDialog::ShowAddresses(uint16_t port) {
    ui_->labelIntro->setText(UiText::tr("Mande o endereço que serve para cada amigo."));
    int position = 0;
    for (const Coop::LocalAddress& address : Coop::DetectLocalAddresses()) {
        const QString text = Coop::FormatHostPort(address.ip, port);
        auto* row = new QFrame(ui_->addressesHost);
        Ui::CoopAddressRow form;
        form.setupUi(row);
        form.labelWho->setText(WhoUses(address));
        form.labelAddress->setText(text);
        form.buttonCopy->setAccessibleName(UiText::tr("Copiar %1").arg(text));
        connect(form.buttonCopy, &QPushButton::clicked, this,
                [button = form.buttonCopy, text]() { CopyWithFeedback(*button, text, UiText::tr("Copiado")); });
        ui_->layoutAddresses->insertWidget(position++, row);   // antes da mola do fim
    }
    ui_->labelFirewall->setText(
        position > 0
            ? UiText::tr("No Windows, permita o DRAW quando o Firewall perguntar. Sem isso, ninguém consegue entrar.")
            : UiText::tr("Nenhuma rede encontrada. Conecte-se à rede local ou a uma VPN (Tailscale, ZeroTier...)."));
}

void CoopInviteDialog::ShowPeople(const std::vector<CoopPerson>& people) {
    FillPeopleList(*ui_->listPeople, people);
    ui_->labelAlone->setVisible(people.size() <= 1);
}

} // namespace Draw
