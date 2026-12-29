#include "coop_room_row.hpp"
#include "../common/ui_icons.hpp"
#include "../common/ui_text.hpp"
#include "../theme/project/coop_theme.hpp"
#include "ui_coop_room_row.h"

#include <algorithm>

namespace Draw {

namespace {

constexpr int kStateIconPx = 16;
constexpr int kTextSlackPx = 2;   // o QLabel pede 1 px além do avanço do texto; sem folga, as colunas desalinham

struct RoomState {
    QString text;
    const char* role;
    QIcon (*icon)(const QColor&, int);
};

RoomState StateOf(const Coop::OnlineRoom& room) {
    if (!room.SameVersion()) {
        return {UiText::tr("Usa outra versão do DRAW"), "hint", &UiIcons::Blocked};
    }
    if (room.IsFull()) {
        return {UiText::tr("Cheia"), "hint", &UiIcons::Blocked};
    }
    if (room.locked) {
        return {UiText::tr("Com senha"), "warn", &UiIcons::Lock};
    }
    return {UiText::tr("Livre"), "good", &UiIcons::Check};
}

QString PeopleText(int people, int capacity) {
    return UiText::tr("%1 de %2").arg(people).arg(capacity);
}

int WidestOf(QLabel& label, const QStringList& texts) {
    label.ensurePolished();   // antes disso a fonte ainda não é a do tema
    int widest = 0;
    for (const QString& text : texts) {
        widest = std::max(widest, label.fontMetrics().horizontalAdvance(text));
    }
    return widest + kTextSlackPx;
}

} // namespace

CoopRoomRow::CoopRoomRow(QWidget* parent) : QWidget(parent), ui_(std::make_unique<Ui::CoopRoomRow>()) {
    ui_->setupUi(this);
    for (QLabel* label : {ui_->labelName, ui_->labelHost}) {
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // o nome comprido é cortado
    }
    // Sem o botão (cheia, senha aberta), as colunas continuam alinhadas com as das outras linhas.
    QSizePolicy keep = ui_->buttonEnter->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    ui_->buttonEnter->setSizePolicy(keep);
    connect(ui_->buttonEnter, &QPushButton::clicked, this, &CoopRoomRow::OnEnter);
    connect(ui_->buttonPasswordEnter, &QPushButton::clicked, this, &CoopRoomRow::OnPasswordGiven);
    connect(ui_->editPassword, &QLineEdit::returnPressed, this, &CoopRoomRow::OnPasswordGiven);
    ui_->boxPassword->hide();
}

CoopRoomRow::~CoopRoomRow() = default;

void CoopRoomRow::Show(const Coop::OnlineRoom& room) {
    room_ = room;
    const RoomState state = StateOf(room);
    ui_->labelPeople->setText(PeopleText(room.people, room.capacity));
    ui_->labelState->setText(state.text);
    ThemeProject::CoopTheme::SetRole(ui_->labelState, state.role);
    ui_->labelIcon->setPixmap(
        state.icon(ThemeProject::CoopTheme::RoleColor(state.role), kStateIconPx).pixmap(kStateIconPx));
    constexpr int kWidestCount = 88;
    ui_->labelPeople->setMinimumWidth(WidestOf(*ui_->labelPeople, {PeopleText(kWidestCount, kWidestCount)}));
    ui_->labelState->setMinimumWidth(WidestOf(
        *ui_->labelState,
        {UiText::tr("Usa outra versão do DRAW"), UiText::tr("Com senha"), UiText::tr("Cheia"), UiText::tr("Livre")}));
    ui_->labelName->setToolTip(room.name.toHtmlEscaped());   // o nome vem de um desconhecido
    ui_->buttonEnter->setAccessibleName(UiText::tr("Entrar em %1").arg(room.name));
    const bool can_enter = room.SameVersion() && !room.IsFull();
    OpenPassword(can_enter && room.locked && !ui_->boxPassword->isHidden());
    ElideNames();
}

void CoopRoomRow::OpenPassword(bool open) {
    ui_->boxPassword->setVisible(open);
    ui_->buttonEnter->setVisible(!open && room_.SameVersion() && !room_.IsFull());
}

void CoopRoomRow::ClosePassword() {
    ui_->editPassword->clear();
    OpenPassword(false);
}

void CoopRoomRow::OnEnter() {
    if (!room_.locked) {
        emit EnterRequested(QString());
        return;
    }
    OpenPassword(true);
    ui_->editPassword->setFocus();
    emit PasswordOpened();
}

void CoopRoomRow::OnPasswordGiven() {
    if (ui_->editPassword->text().isEmpty()) {
        ui_->editPassword->setFocus();
        return;
    }
    emit EnterRequested(ui_->editPassword->text());
}

void CoopRoomRow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    layout()->activate();
    ElideNames();
}

void CoopRoomRow::ElideNames() {
    const auto elide = [](QLabel& label, const QString& text) {
        label.setText(label.fontMetrics().elidedText(text, Qt::ElideRight, label.width()));
    };
    elide(*ui_->labelName, room_.name);
    elide(*ui_->labelHost, UiText::tr("de %1", "quem criou a sala").arg(room_.host));
}

} // namespace Draw
