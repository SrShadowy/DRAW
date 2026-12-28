#include "coop_rooms_dialog.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../../net/coop_address.hpp"
#include "../../net/coop_protocol.hpp"
#include "../../net/coop_room_server.hpp"
#include "../../net/coop_session.hpp"
#include "../common/ui_text.hpp"
#include "coop_dialogs.hpp"
#include "coop_server_dialog.hpp"
#include "ui_coop_rooms_dialog.h"

#include <QHeaderView>
#include <QPushButton>
#include <QTableWidgetItem>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kMinPort = 1024;      // portas abaixo disso exigem administrador
constexpr int kMaxPort = 65535;
constexpr int kMinCapacity = 2;
constexpr int kRefreshIntervalMs = 30 * 1000;   // o que o contrato do servidor pede
constexpr int kRoomIdRole = Qt::UserRole;
enum RoomColumn { kColumnName, kColumnHost, kColumnPeople, kColumnState };
enum WhereIndex { kWhereOnline, kWhereLan };   // a ordem de comboWhere

constexpr char kScopeNote[] =
    DRAW_UI_TEXT("Draw::UiText", "Sincronizam: pinceladas, balde, gradiente, transformar, liquify, filtros, colar, camadas, "
    "Linework, desfazer e refazer. Ainda não: recortar o canvas.");

bool CanEnter(const Coop::OnlineRoom& room) {
    return room.SameVersion() && !room.IsFull();
}

QString DescribeState(const Coop::OnlineRoom& room) {
    if (!room.SameVersion()) {
        return UiText::tr("Outra versão do DRAW");
    }
    if (room.IsFull()) {
        return UiText::tr("Cheia");
    }
    return room.locked ? UiText::tr("Com senha") : UiText::tr("Aberta");
}

} // namespace

CoopRoomsDialog::CoopRoomsDialog(Page page, const QString& nick, const QString& last_address, const QString& server,
                                 QWidget* parent)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopRoomsDialog>()), directory_(Coop::RoomServerUrl(server)) {
    ui_->setupUi(this);
    ui_->editNick->setText(nick);
    ui_->labelScopeNote->setText(UiText::tr(kScopeNote));
    ShowError({});
    ShowServer();
    connect(ui_->buttonServer, &QPushButton::clicked, this, &CoopRoomsDialog::ChooseServer);

    // Salas online
    QHeaderView* header = ui_->tableRooms->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(kColumnName, QHeaderView::Stretch);
    connect(ui_->tableRooms, &QTableWidget::itemSelectionChanged, this, &CoopRoomsDialog::OnRoomSelected);
    connect(ui_->tableRooms, &QTableWidget::cellDoubleClicked, this, [this]() {
        if (SelectedRoom()) {
            accept();
        }
    });
    connect(ui_->buttonRefresh, &QPushButton::clicked, this, &CoopRoomsDialog::RefreshRooms);
    connect(&directory_, &Coop::RoomDirectory::Updated, this, &CoopRoomsDialog::FillRooms);
    connect(&directory_, &Coop::RoomDirectory::Failed, this,
            [this](const QString& reason) { ui_->labelListStatus->setText(reason); });
    refresh_timer_.setInterval(kRefreshIntervalMs);
    connect(&refresh_timer_, &QTimer::timeout, this, &CoopRoomsDialog::RefreshRooms);
    OnRoomSelected();

    // Convite ou IP
    ui_->editAddress->setText(last_address);
    ui_->editAddress->setPlaceholderText(UiText::tr("ex.: KXPT-7M2Q ou 100.101.102.103:%1").arg(Coop::kDefaultPort));
    connect(ui_->editAddress, &QLineEdit::textChanged, this, &CoopRoomsDialog::DescribeTypedAddress);
    DescribeTypedAddress();

    // Criar sala
    ui_->editRoom->setText(UiText::tr("Sala de ") + nick);
    ui_->spinCapacity->setRange(kMinCapacity, static_cast<int>(Coop::kMaxPeers));
    ui_->spinCapacity->setValue(static_cast<int>(Coop::kMaxPeers));
    ui_->spinPort->setRange(kMinPort, kMaxPort);
    ui_->spinPort->setValue(Coop::kDefaultPort);
    for (Coop::RoomMode m : {Coop::RoomMode::PerLayer, Coop::RoomMode::Free, Coop::RoomMode::HostOnly}) {
        ui_->comboMode->addItem(Coop::DescribeRoomMode(m), static_cast<int>(m));
    }
    ui_->labelFirewallNote->setText(RoomFirewallNote());
    connect(ui_->comboWhere, &QComboBox::currentIndexChanged, this, &CoopRoomsDialog::ShowCreateFields);
    connect(ui_->spinPort, &QSpinBox::valueChanged, this, &CoopRoomsDialog::ShowCreateFields);
    connect(ui_->editCreatePassword, &QLineEdit::textChanged, this, &CoopRoomsDialog::ShowCreateFields);
    connect(ui_->checkListed, &QCheckBox::toggled, this, &CoopRoomsDialog::ShowCreateFields);
    ShowCreateFields();

    connect(ui_->buttonBox, &QDialogButtonBox::accepted, this, &CoopRoomsDialog::accept);
    connect(ui_->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    ui_->tabs->setCurrentIndex(static_cast<int>(page));
    connect(ui_->tabs, &QTabWidget::currentChanged, this, &CoopRoomsDialog::OnPageChanged);
}

CoopRoomsDialog::~CoopRoomsDialog() = default;

void CoopRoomsDialog::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    OnPageChanged();   // só aqui: montar a janela não deve ir à rede
}

CoopRoomsDialog::Page CoopRoomsDialog::CurrentPage() const {
    return static_cast<Page>(ui_->tabs->currentIndex());
}

bool CoopRoomsDialog::WantsToCreate() const {
    return CurrentPage() == Page::Create;
}

QString CoopRoomsDialog::Nick() const {
    return ui_->editNick->text().trimmed();
}

void CoopRoomsDialog::OnPageChanged() {
    ShowError({});
    ui_->buttonBox->button(QDialogButtonBox::Ok)
        ->setText(WantsToCreate() ? UiText::tr("Criar sala") : UiText::tr("Entrar"));
    if (CurrentPage() == Page::Online) {
        RefreshRooms();
        refresh_timer_.start();
    } else {
        refresh_timer_.stop();
    }
}

void CoopRoomsDialog::ChooseServer() {
    CoopServerDialog dialog(directory_.Server(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    directory_.SetServer(Coop::RoomServerUrl(dialog.Server()));
    ShowServer();
    if (CurrentPage() == Page::Online) {
        RefreshRooms();
    }
    emit ServerChosen(dialog.Server());
}

void CoopRoomsDialog::ShowServer() {
    const QString server = Coop::FormatRoomServer(directory_.Server());
    ui_->labelServer->setText(server);
    ui_->labelServer->setToolTip(server.toHtmlEscaped());
    DescribeTypedAddress();
}

void CoopRoomsDialog::RefreshRooms() {
    if (directory_.Rooms().empty()) {
        ui_->labelListStatus->setText(
            UiText::tr("Procurando salas... Se o servidor estiver dormindo, leva até 1 minuto."));
    }
    directory_.Refresh();
}

void CoopRoomsDialog::FillRooms() {
    const Coop::OnlineRoom* before = SelectedRoom();
    const QString selected = before ? before->id : QString();
    QTableWidget& table = *ui_->tableRooms;
    const std::vector<Coop::OnlineRoom>& rooms = directory_.Rooms();
    table.setRowCount(static_cast<int>(rooms.size()));
    for (int row = 0; row < table.rowCount(); ++row) {
        const Coop::OnlineRoom& room = rooms[static_cast<size_t>(row)];
        const QString texts[] = {room.name, room.host, QString("%1/%2").arg(room.people).arg(room.capacity),
                                 DescribeState(room)};
        for (int column = kColumnName; column <= kColumnState; ++column) {
            auto* item = new QTableWidgetItem(texts[column]);
            item->setData(kRoomIdRole, room.id);
            item->setToolTip(texts[column].toHtmlEscaped());   // o nome vem de um desconhecido
            if (!CanEnter(room)) {
                item->setFlags(Qt::NoItemFlags);
            }
            table.setItem(row, column, item);
        }
        if (room.id == selected && CanEnter(room)) {
            table.selectRow(row);
        }
    }
    ui_->labelListStatus->setText(rooms.empty() ? UiText::tr("Nenhuma sala aberta agora. Que tal criar uma?")
                                                : UiText::tr("Salas abertas: %1").arg(rooms.size()));
    OnRoomSelected();
}

const Coop::OnlineRoom* CoopRoomsDialog::SelectedRoom() const {
    const auto items = ui_->tableRooms->selectedItems();
    if (items.isEmpty()) {
        return nullptr;
    }
    const QString id = items.front()->data(kRoomIdRole).toString();
    const auto& rooms = directory_.Rooms();
    const auto it = std::find_if(rooms.begin(), rooms.end(), [&](const Coop::OnlineRoom& room) { return room.id == id; });
    return it == rooms.end() ? nullptr : &*it;
}

void CoopRoomsDialog::OnRoomSelected() {
    ShowError({});
    const Coop::OnlineRoom* room = SelectedRoom();
    const bool locked = room && room->locked;
    ui_->labelListPassword->setEnabled(locked);
    ui_->editListPassword->setEnabled(locked);
}

void CoopRoomsDialog::DescribeTypedAddress() {
    ShowError({});
    const QString text = ui_->editAddress->text();
    QString host;
    uint16_t port = 0;
    QString kind;
    if (const auto invite = Coop::ParseInvite(text)) {
        kind = invite->server == directory_.Server()
                   ? UiText::tr("Convite de uma sala online.")
                   : UiText::tr("Convite de uma sala online em %1.").arg(Coop::FormatRoomServer(invite->server));
    } else if (Coop::ParseHostPort(text, host, port)) {
        kind = UiText::tr("Endereço de uma sala na rede local ou VPN.");
    }
    ui_->labelAddressKind->setText(kind);
}

bool CoopRoomsDialog::CreatingOnline() const {
    return ui_->comboWhere->currentIndex() == kWhereOnline;
}

void CoopRoomsDialog::ShowCreateFields() {
    ShowError({});
    const bool online = CreatingOnline();
    ui_->boxOnline->setVisible(online);
    ui_->boxLan->setVisible(!online);
    ui_->editCreatePassword->setPlaceholderText(
        online ? UiText::tr("opcional") : UiText::tr("obrigatória: a sala fica visível na rede"));
    if (!online) {
        ui_->labelAddresses->setText(DescribeRoomAddresses(static_cast<uint16_t>(ui_->spinPort->value())));
        return;
    }
    QString note = UiText::tr("Com senha, o desenho passa cifrado e nem o servidor consegue ver.");
    if (ui_->editCreatePassword->text().isEmpty()) {
        note = ui_->checkListed->isChecked()
                   ? UiText::tr("Sem senha, qualquer pessoa entra, e o servidor poderia ver o desenho.")
                   : UiText::tr("Sem senha, entra quem tiver o convite, e o servidor poderia ver o desenho.");
    }
    ui_->labelOnlineNote->setText(note);
}

QString CoopRoomsDialog::TakeJoinFromList() {
    const Coop::OnlineRoom* room = SelectedRoom();
    if (!room) {
        return UiText::tr("Escolha uma sala da lista.");
    }
    if (room->locked && ui_->editListPassword->text().isEmpty()) {
        return UiText::tr("Essa sala pede senha.");
    }
    join_ = {};
    join_.room_id = room->id;
    join_.room_server = directory_.Server();
    join_.password = room->locked ? ui_->editListPassword->text().toStdString() : std::string();
    return {};
}

QString CoopRoomsDialog::TakeJoinFromAddress() {
    const QString text = ui_->editAddress->text().trimmed();
    CoopJoinRequest request;
    request.typed_address = text;
    request.password = ui_->editJoinPassword->text().toStdString();
    if (const auto invite = Coop::ParseInvite(text)) {
        request.room_id = invite->room_id;
        request.room_server = invite->server;
        request.typed_address = Coop::FormatInvite(invite->room_id, invite->server);
    } else if (Coop::ParseHostPort(text, request.host, request.port)) {
        request.typed_address = Coop::FormatHostPort(request.host, request.port);
    } else {
        return UiText::tr("Isso não é um convite nem um endereço. Use algo como KXPT-7M2Q, IP ou IP:porta.");
    }
    join_ = request;
    return {};
}

QString CoopRoomsDialog::CheckCreate() const {
    if (ui_->editRoom->text().trimmed().isEmpty()) {
        return UiText::tr("Dê um nome para a sala.");
    }
    if (!CreatingOnline() && ui_->editCreatePassword->text().isEmpty()) {
        return UiText::tr("Defina uma senha: a sala fica visível para toda a rede.");
    }
    return {};
}

CoopHostRequest CoopRoomsDialog::HostRequest() const {
    CoopHostRequest r;
    r.room_name = TruncateUtf8(ui_->editRoom->text().trimmed(), Coop::kMaxRoomNameBytes).toStdString();
    r.password = ui_->editCreatePassword->text().toStdString();
    r.online = CreatingOnline();
    r.listed = ui_->checkListed->isChecked();
    r.room_server = directory_.Server();
    r.port = static_cast<uint16_t>(ui_->spinPort->value());
    r.capacity = ui_->spinCapacity->value();
    r.mode = static_cast<Coop::RoomMode>(ui_->comboMode->currentData().toInt());
    return r;
}

void CoopRoomsDialog::ShowError(const QString& text) {
    ui_->labelError->setText(text);
    ui_->labelError->setVisible(!text.isEmpty());
}

void CoopRoomsDialog::accept() {
    QString problem;
    if (!Coop::IsValidNick(Nick().toStdString())) {
        problem = UiText::tr("Apelido inválido: use de 1 a 32 caracteres, sem quebras de linha.");
    } else {
        switch (CurrentPage()) {
            case Page::Online:
                problem = TakeJoinFromList();
                break;
            case Page::Address:
                problem = TakeJoinFromAddress();
                break;
            case Page::Create:
                problem = CheckCreate();
                break;
        }
    }
    ShowError(problem);
    if (problem.isEmpty()) {
        QDialog::accept();
    }
}

} // namespace Draw
