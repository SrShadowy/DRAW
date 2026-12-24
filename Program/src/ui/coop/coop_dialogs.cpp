#include "coop_dialogs.hpp"
#include "../../net/coop_address.hpp"
#include "../../net/coop_protocol.hpp"
#include "../../net/coop_session.hpp"
#include "ui_coop_host_dialog.h"
#include "ui_coop_join_dialog.h"
#include "../../core/base/ui_text_mark.hpp"
#include "../common/ui_text.hpp"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace Draw {

namespace {

constexpr int kMinPort = 1024;      // portas abaixo disso exigem administrador
constexpr int kMaxPort = 65535;
constexpr char kScopeNote[] =
    DRAW_UI_TEXT("Draw::UiText", "Sincronizam: pinceladas, balde, gradiente, transformar, liquify, filtros, colar, camadas, "
    "Linework, desfazer e refazer. Ainda não: recortar o canvas.");
constexpr char kFirewallNote[] =
    DRAW_UI_TEXT("Draw::UiText", "No Windows, permita o DRAW quando o Firewall perguntar, senão ninguém consegue entrar.");

// Corta por BYTES UTF-8 (limite do protocolo), sem partir um caractere ao meio.
QString TruncateUtf8(QString text, size_t max_bytes) {
    while (text.toUtf8().size() > static_cast<qsizetype>(max_bytes)) {
        text.chop(1);
    }
    return text;
}

QString ValidateNick(const QString& nick) {
    if (!Coop::IsValidNick(nick.toStdString())) {
        return UiText::tr("Apelido inválido: use de 1 a 32 caracteres, sem quebras de linha.");
    }
    return {};
}

QLabel* MakeNote(const QString& text) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setStyleSheet("color: palette(mid);");
    return label;
}

void ShowError(QLabel* label, const QString& text) {
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

} // namespace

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
    QDialog dialog(parent);
    dialog.setWindowTitle(UiText::tr("Endereços da sala"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(UiText::tr("Passe um destes endereços para os amigos (use o da mesma rede/VPN):")));
    auto* list = new QLabel(DescribeRoomAddresses(port));
    list->setTextInteractionFlags(Qt::TextSelectableByMouse);
    list->setStyleSheet("font-family: monospace;");
    layout->addWidget(list);
    layout->addWidget(MakeNote(kFirewallNote));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* copy = buttons->addButton(UiText::tr("Copiar o primeiro"), QDialogButtonBox::ActionRole);
    QObject::connect(copy, &QPushButton::clicked, [port]() {
        const auto addresses = Coop::DetectLocalAddresses();
        if (!addresses.empty()) {
            QApplication::clipboard()->setText(Coop::FormatHostPort(addresses.front().ip, port));
        }
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

CoopHostDialog::CoopHostDialog(const QString& default_nick, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopHostDialog>()) {
    // O formulário vive em coop_host_dialog.ui; aqui entram os valores (apelido, porta, modos da sala),
    // as notas compartilhadas e as ligações.
    ui_->setupUi(this);
    nick_ = ui_->editNick;
    nick_->setText(default_nick);
    room_ = ui_->editRoom;
    room_->setText(UiText::tr("Sala de ") + default_nick);
    password_ = ui_->editPassword;
    port_ = ui_->spinPort;
    port_->setRange(kMinPort, kMaxPort);
    port_->setValue(Coop::kDefaultPort);
    mode_ = ui_->comboMode;
    for (Coop::RoomMode m : {Coop::RoomMode::PerLayer, Coop::RoomMode::Free, Coop::RoomMode::HostOnly}) {
        mode_->addItem(Coop::DescribeRoomMode(m), static_cast<int>(m));
    }

    addresses_ = ui_->labelAddresses;
    connect(port_, &QSpinBox::valueChanged, this, &CoopHostDialog::RefreshAddresses);
    RefreshAddresses();

    ui_->labelFirewallNote->setText(UiText::tr(kFirewallNote));
    ui_->labelScopeNote->setText(UiText::tr(kScopeNote));
    error_ = ui_->labelError;
    error_->hide();

    ui_->buttonBox->button(QDialogButtonBox::Ok)->setText(UiText::tr("Criar sala"));
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &CoopHostDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

CoopHostDialog::~CoopHostDialog() = default;

void CoopHostDialog::RefreshAddresses() {
    addresses_->setText(DescribeRoomAddresses(static_cast<uint16_t>(port_->value())));
}

CoopHostRequest CoopHostDialog::Request() const {
    CoopHostRequest r;
    r.nick = nick_->text().trimmed().toStdString();
    r.room_name = TruncateUtf8(room_->text().trimmed(), Coop::kMaxRoomNameBytes).toStdString();
    r.password = password_->text().toStdString();
    r.port = static_cast<uint16_t>(port_->value());
    r.mode = static_cast<Coop::RoomMode>(mode_->currentData().toInt());
    return r;
}

void CoopHostDialog::accept() {
    QString problem = ValidateNick(nick_->text().trimmed());
    if (problem.isEmpty() && password_->text().isEmpty()) {
        problem = UiText::tr("Defina uma senha: a sala fica visível para toda a rede.");
    }
    ShowError(error_, problem);
    if (problem.isEmpty()) {
        QDialog::accept();
    }
}

CoopJoinDialog::CoopJoinDialog(const QString& default_nick, const QString& last_address, QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopJoinDialog>()) {
    // O formulário vive em coop_join_dialog.ui; aqui entram os valores, a nota compartilhada e as ligações.
    ui_->setupUi(this);
    address_ = ui_->editAddress;
    address_->setText(last_address);
    address_->setPlaceholderText(
        UiText::tr("ex.: 100.101.102.103:%1 ou nome.ts.net").arg(Coop::kDefaultPort));
    nick_ = ui_->editNick;
    nick_->setText(default_nick);
    password_ = ui_->editPassword;
    ui_->labelScopeNote->setText(UiText::tr(kScopeNote));
    error_ = ui_->labelError;
    error_->hide();

    ui_->buttonBox->button(QDialogButtonBox::Ok)->setText(UiText::tr("Entrar"));
    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &CoopJoinDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

CoopJoinDialog::~CoopJoinDialog() = default;

void CoopJoinDialog::accept() {
    CoopJoinRequest r;
    QString problem;
    if (!Coop::ParseHostPort(address_->text(), r.host, r.port)) {
        problem = UiText::tr("Endereço inválido. Use IP, hostname ou IP:porta.");
    } else {
        problem = ValidateNick(nick_->text().trimmed());
    }
    ShowError(error_, problem);
    if (!problem.isEmpty()) {
        return;
    }
    r.nick = nick_->text().trimmed().toStdString();
    r.password = password_->text().toStdString();
    request_ = r;
    QDialog::accept();
}

} // namespace Draw
