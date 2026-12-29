#include "coop_room_panel.hpp"
#include "../common/ui_text.hpp"
#include "../theme/project/coop_theme.hpp"
#include "ui_coop_room_panel.h"

#include <QEvent>

namespace Draw {

namespace {

struct LinkRoles {
    const char* frame;
    const char* title;
};

LinkRoles RolesOf(CoopLink link) {
    switch (link) {
        case CoopLink::Opening: return {"card", "hint"};
        case CoopLink::Good: return {"linkgood", "good"};
        case CoopLink::Slow:
        case CoopLink::ServerLost: return {"linkwarn", "warn"};
        case CoopLink::Reconnecting: return {"linkbad", "bad"};
    }
    return {"card", "hint"};
}

} // namespace

CoopLinkText DescribeCoopLink(CoopLink link) {
    switch (link) {
        case CoopLink::Opening:
            return {UiText::tr("Abrindo a sala…"),
                    UiText::tr("Se o servidor estiver dormindo, ele leva até 1 minuto para acordar.")};
        case CoopLink::Good:
            return {UiText::tr("Conexão boa"), UiText::tr("Tudo o que você faz chega aos outros.")};
        case CoopLink::Slow:
            return {UiText::tr("Conexão lenta"),
                    UiText::tr("Os traços dos outros podem demorar a aparecer. Os seus continuam normais na sua tela.")};
        case CoopLink::Reconnecting:
            return {UiText::tr("Reconectando…"),
                    UiText::tr("A conexão caiu. Seu lugar na sala fica guardado por 1 minuto.")};
        case CoopLink::ServerLost:
            return {UiText::tr("Servidor fora do ar"),
                    UiText::tr("Quem já entrou continua na sala. O DRAW está tentando voltar para que mais gente entre.")};
    }
    return {};
}

CoopRoomPanel::CoopRoomPanel(QWidget* parent) : QWidget(parent), ui_(std::make_unique<Ui::CoopRoomPanel>()) {
    ui_->setupUi(this);
    ThemeProject::CoopTheme::Apply(this);
    connect(ui_->buttonOpen, &QPushButton::clicked, this, &CoopRoomPanel::OpenRequested);
    connect(ui_->buttonCopy, &QPushButton::clicked, this, &CoopRoomPanel::ShareRequested);
    connect(ui_->buttonLeave, &QPushButton::clicked, this, &CoopRoomPanel::LeaveRequested);
    connect(ui_->buttonDetails, &QPushButton::clicked, this, [this]() { ShowDetails(ui_->boxDetails->isHidden()); });
    ui_->labelLinkText->installEventFilter(this);
    ShowDetails(false);
    ShowNoRoom();
}

CoopRoomPanel::~CoopRoomPanel() = default;

void CoopRoomPanel::ShowDetails(bool open) {
    ui_->boxDetails->setVisible(open);
    ui_->buttonDetails->setText(open ? UiText::tr("Esconder detalhes") : UiText::tr("Detalhes da conexão"));
}

bool CoopRoomPanel::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Resize) {
        FitLinkText();
    }
    return QWidget::eventFilter(watched, event);
}

// Dentro da pilha de páginas o Qt não calcula a altura pela largura: sem isto o aviso sobra ou corta.
void CoopRoomPanel::FitLinkText() {
    QLabel& text = *ui_->labelLinkText;
    text.setMinimumHeight(0);   // o QLabel nunca responde menos que o mínimo anterior
    text.setFixedHeight(text.heightForWidth(text.width()));
}

void CoopRoomPanel::ShowNoRoom() {
    ui_->pages->setCurrentWidget(ui_->pageEmpty);
}

void CoopRoomPanel::ShowRoom(const CoopRoomView& view) {
    ui_->pages->setCurrentWidget(ui_->pageRoom);
    ui_->labelRoom->setText(view.room);
    ui_->labelRoom->setVisible(!view.room.isEmpty());
    const CoopLinkText link = DescribeCoopLink(view.link);
    const LinkRoles roles = RolesOf(view.link);
    ui_->labelLink->setText(link.title);
    ui_->labelLinkText->setText(link.text);
    FitLinkText();
    ThemeProject::CoopTheme::SetRole(ui_->frameLink, roles.frame);
    ThemeProject::CoopTheme::SetRole(ui_->labelLink, roles.title);
    if (view.people != people_) {   // a latência chega a toda hora; a lista só muda com as pessoas
        people_ = view.people;
        FillPeopleList(*ui_->listPeople, people_);
    }
    ui_->labelRtt->setText(view.link == CoopLink::Reconnecting ? UiText::tr("sem resposta")
                           : view.rtt_ms < 0                   ? UiText::tr("ainda não medida")
                                                               : UiText::tr("%1 ms").arg(view.rtt_ms));
    ui_->labelVia->setText(view.via);
    ui_->buttonCopy->setText(view.share_label);
    ui_->buttonCopy->setVisible(!view.share_label.isEmpty());
    ui_->buttonLeave->setText(view.leave_label);
}

} // namespace Draw
