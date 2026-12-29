#include "coop_server_dialog.hpp"
#include "../../net/coop_room_server.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/project/coop_theme.hpp"
#include "coop_option_frame.hpp"
#include "ui_coop_server_dialog.h"
#include "ui_coop_server_row.h"

#include <QButtonGroup>
#include <QFile>
#include <QFileDialog>
#include <QHostAddress>

namespace Draw {

namespace {

using ProbeState = Coop::RoomServerProbe::State;

struct StateText {
    QString text;
    const char* role;
};

StateText Describe(ProbeState state) {
    switch (state) {
        case ProbeState::Testing: return {UiText::tr("Testando…"), "hint"};
        case ProbeState::Waking: return {UiText::tr("Acordando…"), "warn"};
        case ProbeState::Fast: return {UiText::tr("Rápido"), "good"};
        case ProbeState::Good: return {UiText::tr("Bom", "servidor"), "good"};
        case ProbeState::Slow: return {UiText::tr("Lento", "servidor"), "warn"};
        case ProbeState::Silent: return {UiText::tr("Não responde agora"), "bad"};
    }
    return {};
}

QString InsecureNote() {
    return UiText::tr("Sem https: ponha senha nas salas, senão o desenho passa sem cifra pela internet.");
}

bool IsInsecure(const QUrl& server) {
    return server.scheme() == QStringLiteral("http");
}

struct TypedServer {
    QUrl url;
    bool from_invite = false;
};

// O que a pessoa colou: um convite (vale o servidor dele) ou um endereço. Uma palavra solta seria um
// endereço válido, mas quase sempre é engano: só vale com ponto, porta ou "http://" na frente.
std::optional<TypedServer> ReadTyped(const QString& text) {
    if (const auto invite = Coop::ParseInvite(text)) {
        return TypedServer{invite->server, true};
    }
    const auto server = Coop::ParseRoomServer(text);
    if (!server) {
        return std::nullopt;
    }
    const QString host = server->host();
    const bool looks_right = host.contains('.') || server->port() != -1 || text.contains(QStringLiteral("://")) ||
                             host == QStringLiteral("localhost") || !QHostAddress(host).isNull();
    return looks_right ? std::optional(TypedServer{*server, false}) : std::nullopt;
}

} // namespace

CoopServerDialog::CoopServerDialog(const QUrl& in_use, QWidget* parent, const QString& list_path)
    : QDialog(parent), ui_(std::make_unique<Ui::CoopServerDialog>()), in_use_(in_use), selected_(in_use),
      group_(new QButtonGroup(this)) {
    ui_->setupUi(this);
    ThemeProject::CoopTheme::Apply(this);
    Say({});
    OpenAdd(false);

    const bool damaged = list_.Load(list_path) == CoopServerList::LoadState::Damaged;
    if (list_.KeepInUse(in_use_) || damaged) {
        SaveList();
    }
    if (damaged) {
        Say(UiText::tr("Não consegui ler a sua lista de servidores, então ela recomeça do zero. "
                       "A antiga ficou guardada em %1.").arg(list_.BackupPath()));
    }

    connect(ui_->buttonBack, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui_->buttonUse, &QPushButton::clicked, this, &CoopServerDialog::accept);
    connect(ui_->buttonUndo, &QPushButton::clicked, this, &CoopServerDialog::Undo);
    connect(ui_->buttonAdd, &QPushButton::clicked, this, [this]() { OpenAdd(true); });
    connect(ui_->buttonCancelAdd, &QPushButton::clicked, this, [this]() { OpenAdd(false); });
    connect(ui_->buttonConfirmAdd, &QPushButton::clicked, this, &CoopServerDialog::ConfirmAdd);
    connect(ui_->editNewAddress, &QLineEdit::returnPressed, this, &CoopServerDialog::ConfirmAdd);
    connect(ui_->editNewName, &QLineEdit::returnPressed, this, &CoopServerDialog::ConfirmAdd);
    connect(ui_->editNewAddress, &QLineEdit::textChanged, this, &CoopServerDialog::DescribeNewAddress);
    connect(ui_->buttonImport, &QPushButton::clicked, this, &CoopServerDialog::ChooseListFile);
    connect(&probe_, &Coop::RoomServerProbe::Changed, this, &CoopServerDialog::ShowState);
    FillRows();
}

CoopServerDialog::~CoopServerDialog() = default;

void CoopServerDialog::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    MeasureAll();   // só aqui: montar a janela não deve ir à rede
}

void CoopServerDialog::accept() {
    in_use_ = selected_;
    QDialog::accept();
}

void CoopServerDialog::FillRows() {
    for (QFrame* row : rows_) {
        row->hide();
        row->deleteLater();   // pode ser a linha do botão que acabou de ser clicado
    }
    rows_.clear();
    state_labels_.clear();
    AddRow(list_.NameOf(Coop::RoomServerUrl()), Coop::RoomServerUrl(), false);
    for (const CoopServerEntry& entry : list_.Entries()) {
        AddRow(entry.name, entry.url, true);
    }
    if (isVisible()) {
        MeasureAll();
    }
}

void CoopServerDialog::AddRow(const QString& name, const QUrl& url, bool removable) {
    auto* row = new QFrame(ui_->serversHost);
    Ui::CoopServerRow form;
    form.setupUi(row);
    form.radioServer->setText(QString(name).replace('&', QStringLiteral("&&")));   // "&" não é tecla de acesso aqui
    QString address = removable ? Coop::FormatRoomServer(url) : UiText::tr("Já vem com o programa");
    if (IsInsecure(url)) {
        address += '\n' + InsecureNote();
    }
    form.labelAddress->setText(address);
    form.buttonRemove->setIcon(UiIcons::Trash());
    form.buttonRemove->setAccessibleName(UiText::tr("Tirar %1 da lista").arg(name));
    QSizePolicy keep = form.buttonRemove->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    form.buttonRemove->setSizePolicy(keep);
    form.buttonRemove->setVisible(removable);
    connect(form.buttonRemove, &QToolButton::clicked, this, [this, url]() { Remove(url); });
    group_->addButton(form.radioServer);
    form.radioServer->setChecked(url == selected_);
    MakeOptionFrame(*row, *form.radioServer);
    connect(form.radioServer, &QRadioButton::toggled, this, [this, url](bool on) {
        if (on) {
            selected_ = url;
        }
    });
    ui_->layoutServers->insertWidget(static_cast<int>(rows_.size()), row);   // antes da mola do fim
    rows_.push_back(row);
    state_labels_[url] = form.labelState;
    ShowState(url);
}

void CoopServerDialog::ShowState(const QUrl& url) {
    const auto it = state_labels_.find(url);
    if (it == state_labels_.end()) {
        return;
    }
    const StateText state = Describe(probe_.StateOf(url));
    it->second->setText(state.text);
    ThemeProject::CoopTheme::SetRole(it->second, state.role);
}

void CoopServerDialog::MeasureAll() {
    for (const auto& [url, label] : state_labels_) {
        probe_.Measure(url);
    }
}

void CoopServerDialog::OpenAdd(bool open) {
    ui_->boxAdd->setVisible(open);
    ui_->boxButtons->setVisible(!open);
    ui_->editNewAddress->clear();
    ui_->editNewName->clear();
    DescribeNewAddress();
    if (open) {
        Say({});
        ui_->editNewAddress->setFocus();
    }
}

void CoopServerDialog::DescribeNewAddress() {
    const auto typed = ReadTyped(ui_->editNewAddress->text());
    QString note = UiText::tr("Quem cuida do servidor passa o endereço. Também dá para colar um convite dele.");
    const char* role = "hint";
    if (typed && IsInsecure(typed->url)) {
        note = InsecureNote();
        role = "warn";
    } else if (typed && typed->from_invite) {
        note = UiText::tr("Peguei o servidor do convite: %1").arg(Coop::FormatRoomServer(typed->url));
        role = "good";
    }
    ui_->labelAddNote->setText(note);
    ThemeProject::CoopTheme::SetRole(ui_->labelAddNote, role);
}

void CoopServerDialog::ConfirmAdd() {
    const auto typed = ReadTyped(ui_->editNewAddress->text());
    if (!typed) {
        ui_->labelAddNote->setText(
            UiText::tr("Não reconheci esse endereço. Ele costuma ser assim: salas.exemplo.com"));
        ThemeProject::CoopTheme::SetRole(ui_->labelAddNote, "bad");
        return;
    }
    const auto result = list_.Add(ui_->editNewName->text(), typed->url);
    if (result == CoopServerList::AddState::Full) {
        ui_->labelAddNote->setText(
            UiText::tr("A lista está cheia: cabem %1 servidores. Tire um para pôr outro.").arg(kMaxCoopServers));
        ThemeProject::CoopTheme::SetRole(ui_->labelAddNote, "bad");
        return;
    }
    const QString name = list_.NameOf(typed->url);
    selected_ = typed->url;
    OpenAdd(false);
    if (result == CoopServerList::AddState::Added) {
        Say(UiText::tr("%1 foi adicionado.").arg(name));
        SaveList();
    } else {
        Say(UiText::tr("Esse já estava na lista: %1.").arg(name));
    }
    FillRows();
}

void CoopServerDialog::Remove(const QUrl& url) {
    Snapshot before{list_.Entries(), selected_, in_use_};
    const QString name = list_.NameOf(url);
    list_.Remove(url);
    for (QUrl* pointer : {&selected_, &in_use_}) {
        if (*pointer == url) {
            *pointer = Coop::RoomServerUrl();
        }
    }
    Say(UiText::tr("%1 saiu da lista.").arg(name), std::move(before));
    SaveList();
    FillRows();
}

void CoopServerDialog::Undo() {
    if (!undo_) {
        return;
    }
    list_.SetEntries(std::move(undo_->entries));
    selected_ = undo_->selected;
    in_use_ = undo_->in_use;
    Say({});
    SaveList();
    FillRows();
}

void CoopServerDialog::ChooseListFile() {
    const QString path = QFileDialog::getOpenFileName(this, UiText::tr("Abrir uma lista de servidores"), {},
                                                      UiText::tr("Lista de servidores (*.json)"));
    if (!path.isEmpty()) {
        ImportFile(path);
    }
}

void CoopServerDialog::ImportFile(const QString& path) {
    QFile file(path);
    Snapshot before{list_.Entries(), selected_, in_use_};
    const auto count = file.open(QIODevice::ReadOnly) ? list_.Import(file.read(kMaxCoopServersFileBytes + 1))
                                                      : std::nullopt;
    if (!count) {
        Say(UiText::tr("Esse arquivo não é uma lista de servidores do DRAW."));
        return;
    }
    QStringList said;
    if (count->added > 0) {
        said << UiText::tr("Servidores adicionados: %1.").arg(count->added);
    } else if (count->repeated > 0 && count->no_room == 0) {
        said << UiText::tr("Você já tem os servidores dessa lista.");
    } else if (count->no_room == 0) {
        said << UiText::tr("Não há nenhum servidor que sirva nessa lista.");
    }
    if (count->no_room > 0) {
        said << UiText::tr("Ficaram de fora %1: a lista cheia tem %2.").arg(count->no_room).arg(kMaxCoopServers);
    }
    if (count->added == 0) {
        Say(said.join(' '));
        return;
    }
    Say(said.join(' '), std::move(before));
    SaveList();
    FillRows();
}

void CoopServerDialog::SaveList() {
    if (!list_.Save()) {
        Say(UiText::tr("Não consegui gravar a lista de servidores: a mudança vale só nesta janela."), undo_);
    }
}

void CoopServerDialog::Say(const QString& text, std::optional<Snapshot> undo) {
    undo_ = std::move(undo);
    ui_->labelMessage->setText(text);
    ui_->boxMessage->setVisible(!text.isEmpty());
    ui_->buttonUndo->setVisible(undo_.has_value());
}

} // namespace Draw
