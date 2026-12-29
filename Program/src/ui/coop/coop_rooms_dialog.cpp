#include "coop_rooms_dialog.hpp"
#include "../../net/coop_address.hpp"
#include "../../net/coop_protocol.hpp"
#include "../../net/coop_room_server.hpp"
#include "../../net/coop_session.hpp"
#include "../common/ui_text.hpp"
#include "../theme/project/coop_theme.hpp"
#include "coop_dialogs.hpp"
#include "coop_option_frame.hpp"
#include "coop_room_row.hpp"
#include "coop_server_dialog.hpp"
#include "coop_server_list.hpp"
#include "ui_coop_rooms_dialog.h"

#include <QButtonGroup>
#include <QPushButton>
#include <set>

namespace Draw {

namespace {

constexpr int kMinPort = 1024;      // portas abaixo disso exigem administrador
constexpr int kMaxPort = 65535;
constexpr int kMinCapacity = 2;
constexpr int kRefreshIntervalMs = 30 * 1000;   // o que o contrato do servidor pede

void ShowNote(QLabel& label, const QString& text, const char* role) {
    label.setText(text);
    ThemeProject::CoopTheme::SetRole(&label, role);
}

// Um convite pela metade seria um nome de computador válido: sozinho, sem ponto nem porta, não vale.
bool ReadAddress(const QString& text, QString& host, uint16_t& port) {
    const bool looks_right = text.contains('.') || text.contains(':') ||
                             text.trimmed() == QStringLiteral("localhost");
    return looks_right && Coop::ParseHostPort(text, host, port);
}

// Como quem cria a sala lê as opções (DescribeRoomMode fala com todo mundo).
QString DescribeModeToHost(Coop::RoomMode mode) {
    switch (mode) {
        case Coop::RoomMode::PerLayer: return UiText::tr("Cada um nas suas camadas");
        case Coop::RoomMode::Free: return UiText::tr("Todos em todas as camadas");
        case Coop::RoomMode::HostOnly: return UiText::tr("Só eu pinto");
    }
    return {};
}

} // namespace

CoopRoomsDialog::CoopRoomsDialog(Page page, const QString& nick, const QString& last_address, const QString& server,
                                 QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopRoomsDialog>()), directory_(Coop::RoomServerUrl(server)) {
    ui_->setupUi(this);
    ThemeProject::CoopTheme::Apply(this);
    ui_->editNick->setText(nick);
    WireHome(last_address);
    WireCreate();
    ShowServer();
    OpenPage(page);
}

CoopRoomsDialog::~CoopRoomsDialog() = default;

void CoopRoomsDialog::WireHome(const QString& last_address) {
    ui_->labelHomeError->hide();
    ui_->editAddress->setText(last_address);
    connect(ui_->editNick, &QLineEdit::textChanged, this, [this]() {
        ui_->labelHomeError->hide();
        if (!ui_->editRoom->isModified()) {
            ui_->editRoom->setText(UiText::tr("Sala de ") + Nick());
        }
    });
    connect(ui_->editAddress, &QLineEdit::textChanged, this, &CoopRoomsDialog::DescribeTypedAddress);
    connect(ui_->editAddress, &QLineEdit::returnPressed, this, &CoopRoomsDialog::JoinTyped);
    connect(ui_->editJoinPassword, &QLineEdit::returnPressed, this, &CoopRoomsDialog::JoinTyped);
    connect(ui_->buttonJoin, &QPushButton::clicked, this, &CoopRoomsDialog::JoinTyped);
    connect(ui_->buttonServer, &QPushButton::clicked, this, &CoopRoomsDialog::ChooseServer);
    connect(ui_->buttonCreate, &QPushButton::clicked, this, [this]() {
        if (NickIsGood()) {
            OpenPage(Page::Create);
        }
    });
    connect(&directory_, &Coop::RoomDirectory::Updated, this, &CoopRoomsDialog::FillRooms);
    connect(&directory_, &Coop::RoomDirectory::Failed, this, [this](const QString& reason) {
        ui_->labelListStatus->setText(reason);
        ui_->labelListStatus->show();
    });
    refresh_timer_.setInterval(kRefreshIntervalMs);
    connect(&refresh_timer_, &QTimer::timeout, this, &CoopRoomsDialog::RefreshRooms);
}

void CoopRoomsDialog::WireCreate() {
    ui_->editRoom->setText(UiText::tr("Sala de ") + Nick());
    ui_->spinCapacity->setRange(kMinCapacity, static_cast<int>(Coop::kMaxPeers));
    ui_->spinCapacity->setValue(static_cast<int>(Coop::kMaxPeers));
    ui_->spinPort->setRange(kMinPort, kMaxPort);
    ui_->spinPort->setValue(Coop::kDefaultPort);
    for (Coop::RoomMode m : {Coop::RoomMode::PerLayer, Coop::RoomMode::Free, Coop::RoomMode::HostOnly}) {
        ui_->comboMode->addItem(DescribeModeToHost(m), static_cast<int>(m));
    }
    auto* who = new QButtonGroup(this);
    ui_->radioInvite->setChecked(true);
    for (const auto& [frame, radio] : {std::pair(ui_->optionInvite, ui_->radioInvite),
                                       std::pair(ui_->optionPublic, ui_->radioPublic),
                                       std::pair(ui_->optionLan, ui_->radioLan)}) {
        who->addButton(radio);
        MakeOptionFrame(*frame, *radio);
        connect(radio, &QRadioButton::toggled, this, &CoopRoomsDialog::ShowCreateFields);
    }
    connect(ui_->editCreatePassword, &QLineEdit::textChanged, this, &CoopRoomsDialog::ShowCreateFields);
    connect(ui_->editRoom, &QLineEdit::textChanged, ui_->labelCreateError, &QLabel::clear);
    connect(ui_->editRoom, &QLineEdit::returnPressed, this, &CoopRoomsDialog::ConfirmCreate);
    connect(ui_->editCreatePassword, &QLineEdit::returnPressed, this, &CoopRoomsDialog::ConfirmCreate);
    connect(ui_->buttonMore, &QPushButton::clicked, this, [this]() { ShowMoreOptions(ui_->boxMore->isHidden()); });
    connect(ui_->buttonCreateServer, &QPushButton::clicked, this, &CoopRoomsDialog::ChooseServer);
    connect(ui_->buttonBack, &QPushButton::clicked, this, [this]() { OpenPage(Page::Home); });
    connect(ui_->buttonConfirmCreate, &QPushButton::clicked, this, &CoopRoomsDialog::ConfirmCreate);
    ShowMoreOptions(false);
    ShowCreateFields();
}

void CoopRoomsDialog::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    OpenPage(CurrentPage());   // só aqui a lista é pedida: montar a janela não deve ir à rede
}

CoopRoomsDialog::Page CoopRoomsDialog::CurrentPage() const {
    return static_cast<Page>(ui_->pages->currentIndex());
}

bool CoopRoomsDialog::WantsToCreate() const {
    return CurrentPage() == Page::Create;
}

QString CoopRoomsDialog::Nick() const {
    return ui_->editNick->text().trimmed();
}

bool CoopRoomsDialog::NickIsGood() {
    const bool good = Coop::IsValidNick(Nick().toStdString());
    if (!good) {
        ui_->labelHomeError->setText(UiText::tr("Escreva o seu nome na sala, com até 32 caracteres."));
        OpenPage(Page::Home);
        ui_->editNick->setFocus();
    }
    ui_->labelHomeError->setVisible(!good);
    return good;
}

void CoopRoomsDialog::OpenPage(Page page) {
    ui_->pages->setCurrentIndex(static_cast<int>(page));
    if (page == Page::Create) {
        refresh_timer_.stop();
        return;
    }
    DescribeTypedAddress();
    if (isVisible()) {
        RefreshRooms();
        refresh_timer_.start();
    }
}

void CoopRoomsDialog::ChooseServer() {
    CoopServerDialog dialog(directory_.Server(), this);
    dialog.exec();
    // Mesmo com "Voltar" a lista pode ter mudado: um nome novo, ou o servidor em uso tirado dela.
    const bool changed = dialog.InUse() != directory_.Server();
    directory_.SetServer(dialog.InUse());
    ShowServer();
    if (!changed) {
        return;
    }
    if (CurrentPage() == Page::Home) {
        RefreshRooms();
    }
    const bool is_default = dialog.InUse() == Coop::RoomServerUrl();
    emit ServerChosen(is_default ? QString() : Coop::FormatRoomServer(dialog.InUse()));
}

void CoopRoomsDialog::ShowServer() {
    CoopServerList list;
    list.Load(CoopServerList::DefaultPath());
    // Nas duas telas: quem vai direto em "Criar sala" não passa pela lista.
    for (QPushButton* button : {ui_->buttonServer, ui_->buttonCreateServer}) {
        button->setText(
            UiText::tr("Servidor: %1 (trocar)").arg(list.NameOf(directory_.Server()).replace('&', QStringLiteral("&&"))));
        button->setToolTip(Coop::FormatRoomServer(directory_.Server()).toHtmlEscaped());
    }
    DescribeTypedAddress();
}

void CoopRoomsDialog::RefreshRooms() {
    if (directory_.Rooms().empty()) {
        ui_->labelListStatus->setText(
            UiText::tr("Procurando salas... Se o servidor estiver dormindo, leva até 1 minuto."));
        ui_->labelListStatus->show();
    }
    directory_.Refresh();
}

void CoopRoomsDialog::FillRooms() {
    const std::vector<Coop::OnlineRoom>& rooms = directory_.Rooms();
    std::set<QString> open;
    int position = 0;
    for (const Coop::OnlineRoom& room : rooms) {
        if (!open.insert(room.id).second) {
            continue;
        }
        CoopRoomRow*& row = rows_[room.id];
        if (!row) {
            row = MakeRow(room.id);
        }
        if (ui_->layoutRooms->indexOf(row) != position) {
            ui_->layoutRooms->removeWidget(row);
            ui_->layoutRooms->insertWidget(position, row);
        }
        ++position;
        row->Show(room);
    }
    std::erase_if(rows_, [&](const auto& item) {
        if (open.contains(item.first)) {
            return false;
        }
        item.second->hide();
        item.second->deleteLater();
        return true;
    });
    ui_->labelListStatus->setText(UiText::tr("Nenhuma sala aberta agora. Que tal criar uma?"));
    ui_->labelListStatus->setVisible(rooms.empty());
}

CoopRoomRow* CoopRoomsDialog::MakeRow(const QString& room_id) {
    auto* row = new CoopRoomRow(ui_->roomsHost);
    row->setObjectName("room_" + room_id);
    connect(row, &CoopRoomRow::EnterRequested, this,
            [this, room_id](const QString& password) { JoinListed(room_id, password); });
    connect(row, &CoopRoomRow::PasswordOpened, this, [this, row]() {
        for (const auto& [id, other] : rows_) {
            if (other != row) {
                other->ClosePassword();
            }
        }
    });
    return row;
}

void CoopRoomsDialog::DescribeTypedAddress() {
    const QString text = ui_->editAddress->text();
    QString host;
    uint16_t port = 0;
    const auto invite = Coop::ParseInvite(text);
    const bool known = invite || ReadAddress(text, host, port);
    ui_->editJoinPassword->setVisible(known);
    if (!known) {
        ShowNote(*ui_->labelAddressKind, UiText::tr("Quem criou a sala manda o convite para você."), "hint");
    } else if (!invite) {
        ShowNote(*ui_->labelAddressKind, UiText::tr("Endereço de uma sala na sua rede ou VPN."), "good");
    } else if (invite->server == directory_.Server()) {
        ShowNote(*ui_->labelAddressKind, UiText::tr("Convite reconhecido."), "good");
    } else {
        const QString code = Coop::FormatInvite(invite->room_id, Coop::RoomServerUrl());
        ShowNote(*ui_->labelAddressKind,
                 UiText::tr("Sala %1, no servidor %2.").arg(code, Coop::FormatRoomServer(invite->server)), "good");
    }
}

bool CoopRoomsDialog::CreatingOnline() const {
    return !ui_->radioLan->isChecked();
}

void CoopRoomsDialog::ShowCreateFields() {
    const bool online = CreatingOnline();
    ui_->labelCreateError->clear();
    ui_->labelPort->setVisible(!online);
    ui_->spinPort->setVisible(!online);
    ui_->buttonCreateServer->setVisible(online);   // na rede local não há servidor
    ui_->labelPassword->setText(online ? UiText::tr("Senha (opcional)") : UiText::tr("Senha"));
    QString note = UiText::tr("O desenho passa cifrado. Nem o servidor consegue ver.");
    if (!online) {
        note = UiText::tr("A rede inteira consegue ver a sala, por isso ela precisa de senha.");
    } else if (ui_->editCreatePassword->text().isEmpty()) {
        note = ui_->radioPublic->isChecked()
                   ? UiText::tr("Sem senha, qualquer pessoa entra, e o servidor poderia ver o desenho.")
                   : UiText::tr("Sem senha, entra quem tiver o convite, e o servidor poderia ver o desenho.");
    }
    ShowNote(*ui_->labelPasswordNote, note, "hint");
}

void CoopRoomsDialog::ShowMoreOptions(bool open) {
    ui_->boxMore->setVisible(open);
    ui_->buttonMore->setText(open ? UiText::tr("Menos opções") : UiText::tr("Mais opções"));
}

void CoopRoomsDialog::JoinTyped() {
    const QString text = ui_->editAddress->text().trimmed();
    CoopJoinRequest request;
    request.typed_address = text;
    request.password = ui_->editJoinPassword->text().toStdString();
    if (const auto invite = Coop::ParseInvite(text)) {
        request.room_id = invite->room_id;
        request.room_server = invite->server;
        request.typed_address = Coop::FormatInvite(invite->room_id, invite->server);
    } else if (ReadAddress(text, request.host, request.port)) {
        request.typed_address = Coop::FormatHostPort(request.host, request.port);
    } else {
        ShowNote(*ui_->labelAddressKind,
                 text.isEmpty() ? UiText::tr("Cole o convite primeiro.")
                                : UiText::tr("Isso não parece um convite. Confira se copiou inteiro, como KXPT-7M2Q."),
                 "bad");
        ui_->editAddress->setFocus();
        return;
    }
    if (NickIsGood()) {
        join_ = request;
        accept();
    }
}

void CoopRoomsDialog::JoinListed(const QString& room_id, const QString& password) {
    if (!NickIsGood()) {
        return;
    }
    join_ = {};
    join_.room_id = room_id;
    join_.room_server = directory_.Server();
    join_.password = password.toStdString();
    accept();
}

void CoopRoomsDialog::ConfirmCreate() {
    if (!NickIsGood()) {
        return;
    }
    if (ui_->editRoom->text().trimmed().isEmpty()) {
        ui_->labelCreateError->setText(UiText::tr("Dê um nome para a sala."));
        ui_->editRoom->setFocus();
        return;
    }
    if (!CreatingOnline() && ui_->editCreatePassword->text().isEmpty()) {
        ShowNote(*ui_->labelPasswordNote, UiText::tr("Escolha uma senha para criar a sala na sua rede."), "bad");
        ui_->editCreatePassword->setFocus();
        return;
    }
    accept();
}

CoopHostRequest CoopRoomsDialog::HostRequest() const {
    CoopHostRequest r;
    r.room_name = TruncateUtf8(ui_->editRoom->text().trimmed(), Coop::kMaxRoomNameBytes).toStdString();
    r.password = ui_->editCreatePassword->text().toStdString();
    r.online = CreatingOnline();
    r.listed = ui_->radioPublic->isChecked();
    r.room_server = directory_.Server();
    r.port = static_cast<uint16_t>(ui_->spinPort->value());
    r.capacity = ui_->spinCapacity->value();
    r.mode = static_cast<Coop::RoomMode>(ui_->comboMode->currentData().toInt());
    return r;
}

} // namespace Draw
