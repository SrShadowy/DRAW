#include "creator_window.hpp"
#include "ui_creator_window.h"

#include "../common/ui_text.hpp"
#include "creator_inspector.hpp"
#include "creator_look.hpp"
#include "creator_stage.hpp"
#include "../document/document_controller.hpp"
#include "../interface/piece_icons.hpp"
#include "creator_tabs.hpp"
#include "edit_overlay.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_file.hpp"
#include "../interface/live_shell.hpp"
#include "../main_window/startmain.h"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../interface/theme_shades.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolButton>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {

constexpr int kTabsWidthPx = 332;
constexpr int kInspectorWidthPx = 304;
constexpr int kLogoPx = 32;
constexpr int kPickerBottomPx = 16;
constexpr int kSampleScale = 2;

struct ScreenSize {
    const char* name;
    QSize size;
};
constexpr ScreenSize kScreens[] = {
    {QT_TRANSLATE_NOOP("Draw::UiText", "Notebook"), {1366, 768}},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Tablet"), {1280, 800}},
    {"Full HD", {1920, 1080}},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Grande"), {2560, 1440}},
};
constexpr int kDefaultScreen = 2;

QString ScreenText(const ScreenSize& screen, bool with_size) {
    const QString name = UiText::tr(screen.name);
    return with_size ? QStringLiteral("%1  %2 × %3").arg(name).arg(screen.size.width()).arg(screen.size.height()) : name;
}

// A que o DRAW usa; com os painéis de sempre, um bom ponto de partida.
InterfaceSpec InUseNow() {
    return FindInterface(ChosenInterface()).value_or(*FindFactory(QStringLiteral("essencial")));
}

} // namespace

CreatorWindow::CreatorWindow(const QString& request) : ui_(std::make_unique<Ui::CreatorWindow>()) {
    ui_->setupUi(this);
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString& text) {
        statusBar()->setVisible(!text.isEmpty());   // sem recado, sem faixa vazia
    });
    statusBar()->hide();
    Dress(*statusBar(), Look::kBar);   // o estilo vai em cada parte, nunca na janela: dali desceria para o DRAW
    in_use_ = InUseNow();
    // Antes de criar a janela do DRAW: parte dos painéis lê o tema uma vez só, quando nasce.
    const InterfaceSpec start = FindInterface(request).value_or(in_use_);
    Draw::Theme::SetActive(BuildTheme(start.theme));
    draw_ = new StartMain();
    OpenSample();
    shell_ = LiveShell::Install(*draw_);
    shell_->KeepFloatsInside();
    model_.Start(start);
    BuildBar();
    BuildCenter();
    ShowSpec();
    ConnectAll();
    SetScreen(kDefaultScreen);
    qApp->installEventFilter(this);
}

CreatorWindow::~CreatorWindow() {
    qApp->removeEventFilter(this);
    // O DRAW sai primeiro: o painel e a película leem dele.
    delete inspector_;
    delete draw_;
}

EditOverlay& CreatorWindow::Overlay() noexcept {
    return stage_->Overlay();
}

// Um desenho de verdade no meio: com a folha em branco não dá para julgar a interface.
void CreatorWindow::OpenSample() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(folder);
    const QString path = QDir(folder).filePath(QStringLiteral("Lago ao entardecer.png"));
    if (!QFile::exists(path)) {
        const QImage small(QStringLiteral(":/creator/sample.png"));
        small.scaled(small.size() * kSampleScale, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(path);
    }
    Draw::DocumentController::OpenFilePath(*draw_, path);
}

void CreatorWindow::BuildBar() {
    Dress(*ui_->bar, Look::kBar);
    ui_->logo->setPixmap(QIcon(QStringLiteral(":/icons/draw.png")).pixmap(kLogoPx));
    const auto draw_icon = [](QToolButton& button, const QString& name) {
        QIcon icon = PieceIcon(name, QColor(Look::kInk));
        icon.addPixmap(PieceIcon(name, QColor(Look::kLine)).pixmap(kPieceIconPx), QIcon::Disabled);
        button.setIcon(icon);
        button.setIconSize(QSize(kPieceIconPx, kPieceIconPx));
    };
    draw_icon(*ui_->undo, QStringLiteral("desf"));
    draw_icon(*ui_->redo, QStringLiteral("refazer"));
    for (QPushButton* button : ui_->bar->findChildren<QPushButton*>()) {
        button->setCursor(Qt::PointingHandCursor);
    }
    connect(ui_->undo, &QToolButton::clicked, &model_, &Model::Undo);
    connect(ui_->redo, &QToolButton::clicked, &model_, &Model::Redo);
    connect(ui_->test, &QPushButton::clicked, this, [this]() { SetTesting(!testing_); });
    connect(ui_->importFile, &QPushButton::clicked, this, &CreatorWindow::Import);
    connect(ui_->exportFile, &QPushButton::clicked, this, &CreatorWindow::Export);
    connect(ui_->save, &QPushButton::clicked, this, &CreatorWindow::Save);
    connect(ui_->use, &QPushButton::clicked, this, &CreatorWindow::Use);
    ui_->confirmBar->setAttribute(Qt::WA_StyledBackground);
    ui_->confirmBar->setStyleSheet(CreatorStyle());
    connect(ui_->keep, &QPushButton::clicked, this, [this]() { FinishUse(true); });
    connect(ui_->back, &QPushButton::clicked, this, [this]() { FinishUse(false); });
    ui_->confirmBar->hide();
}

void CreatorWindow::BuildCenter() {
    tabs_ = new CreatorTabs(model_, ui_->center);
    Dress(*tabs_, Look::kPanel);
    tabs_->setFixedWidth(kTabsWidthPx);
    stage_ = new Stage(model_, *draw_, *shell_, ui_->center);
    stage_->installEventFilter(this);
    inspector_ = new CreatorInspector(model_, *shell_, ui_->center);
    Dress(*inspector_, Look::kPanel);
    inspector_->setFixedWidth(kInspectorWidthPx);
    ui_->columns->addWidget(tabs_);
    ui_->columns->addWidget(stage_, 1);
    ui_->columns->addWidget(inspector_);
    BuildScreenPicker();
}

void CreatorWindow::BuildScreenPicker() {
    QStringList names;
    for (const ScreenSize& screen : kScreens) {
        names << ScreenText(screen, true);
    }
    screen_box_ = new QWidget(stage_);
    screen_box_->setObjectName(QStringLiteral("screenPicker"));
    screen_box_->setAttribute(Qt::WA_StyledBackground);
    screen_box_->setStyleSheet(CreatorStyle() + QStringLiteral("#segmented { background: transparent; }"
                                                              "QPushButton[role=\"segment\"] { padding: 7px 12px; }"));
    auto* box = new QHBoxLayout(screen_box_);
    box->setContentsMargins(2, 2, 2, 2);
    screen_ = new Segmented(names, screen_box_, true);
    box->addWidget(screen_);
}

void CreatorWindow::PlaceScreenPicker() {
    // Janela estreita: só os nomes; a medida fica na dica.
    for (const bool with_size : {true, false}) {
        for (int i = 0; i < static_cast<int>(std::size(kScreens)); ++i) {
            screen_->SetText(i, ScreenText(kScreens[i], with_size));
            screen_->SetHint(i, ScreenText(kScreens[i], true));
        }
        screen_->layout()->activate();
        screen_box_->adjustSize();
        if (screen_box_->width() <= stage_->width()) {
            break;
        }
    }
    screen_box_->move((stage_->width() - screen_box_->width()) / 2,
                      stage_->height() - screen_box_->height() - kPickerBottomPx);
    screen_box_->raise();
}

void CreatorWindow::ConnectAll() {
    connect(&model_, &Model::changed, this, &CreatorWindow::ShowSpec);
    connect(screen_, &Segmented::picked, this, &CreatorWindow::SetScreen);
    connect(tabs_, &CreatorTabs::deleteRequested, this, &CreatorWindow::AskDelete);
    connect(shell_, &LiveShell::arrangementChanged, this, [this]() {
        model_.Edit([this](InterfaceSpec& s) { s.CopyLayoutFrom(shell_->Spec()); });
    });
    connect(shell_, &LiveShell::interfacePickRequested, this, &CreatorWindow::PickInterface);
    // Aqui o tema na tela é o da interface em edição: trocar gravaria por cima do tema da pessoa.
    connect(shell_, &LiveShell::themeSwitchRequested, this, [this]() {
        statusBar()->showMessage(UiText::tr("No DRAW, este botão troca entre o seu tema claro e o escuro."), kMessageMs);
    });
    countdown_.setInterval(1000);
    connect(&countdown_, &QTimer::timeout, this, [this]() {
        --seconds_left_;
        ui_->confirmText->setText(UiText::tr("Manter esta interface? Volta sozinha em %1 s.").arg(seconds_left_));
        if (seconds_left_ <= 0) {
            FinishUse(false);
        }
    });
}

void CreatorWindow::ShowSpec() {
    const InterfaceSpec& spec = model_.Spec();
    const bool first = shown_.name.isEmpty();
    if (first || !(shown_.theme == spec.theme)) {
        shown_.theme = spec.theme;
        ShowTheme();
    }
    // Compara com o que está na tela: o que o usuário arrastou no teste já está montado.
    if (first || !shell_->Spec().SameLayout(spec)) {
        shell_->SetSpec(spec);
        shell_->SetEditing(!testing_);
    }
    shown_ = spec;
    const QString origin = spec.IsFactory()          ? UiText::tr("De fábrica. Ao mexer, vira uma cópia sua.")
                           : spec.based_on.isEmpty() ? UiText::tr("Sua interface")
                                                     : UiText::tr("Feita a partir de %1").arg(spec.based_on);
    ui_->subtitle->setText(ShownName(spec) + QStringLiteral(" · ") + origin);
    ui_->undo->setEnabled(model_.CanUndo());
    ui_->redo->setEnabled(model_.CanRedo());
}

void CreatorWindow::ShowTheme() {
    Draw::Theme::SetActive(BuildTheme(model_.Spec().theme));
    Draw::Theme::Apply(draw_);
    LiveTheme::NotifyChanged();   // listas e ícones que se pintam fora da folha de estilos
}

void CreatorWindow::SetTesting(bool on) {
    testing_ = on;
    shell_->SetEditing(!on);
    tabs_->setVisible(!on);
    inspector_->setVisible(!on);
    ui_->test->setText(on ? UiText::tr("Voltar a editar") : UiText::tr("Testar"));
    if (on) {
        draw_->GetCanvasWidget()->setFocus();
    }
    stage_->SetTesting(on);
    screen_box_->raise();
}

void CreatorWindow::SetScreen(int index) {
    screen_->SetCurrent(index);
    stage_->SetScreen(kScreens[index].size);
    PlaceScreenPicker();
}

void CreatorWindow::Use() {
    if (!HasMenu(model_.Spec())) {
        statusBar()->showMessage(UiText::tr("Ponha o menu numa zona ligada antes de usar: sem ele não há como "
                                                "voltar às Preferências do DRAW."), kMessageMs);
        return;
    }
    SetTesting(true);
    seconds_left_ = kConfirmSeconds;
    ui_->confirmText->setText(UiText::tr("Manter esta interface? Volta sozinha em %1 s.").arg(seconds_left_));
    ui_->confirmBar->show();
    countdown_.start();
}

void CreatorWindow::FinishUse(bool keep) {
    if (seconds_left_ <= 0 && !countdown_.isActive()) {
        return;
    }
    countdown_.stop();
    seconds_left_ = 0;
    ui_->confirmBar->hide();
    if (!keep) {
        model_.Open(in_use_);
        statusBar()->showMessage(UiText::tr("Voltou a interface de antes."), kMessageMs);
    } else if (KeepInUse()) {
        statusBar()->showMessage((UsesInterfaceColors() ? UiText::tr("\"%1\" está em uso no DRAW, com as cores dela.")
                                                        : UiText::tr("\"%1\" está em uso no DRAW, com o tema das Preferências."))
                                     .arg(ShownName(in_use_)));
    }
    SetTesting(false);
}

void CreatorWindow::Rescue() {
    countdown_.stop();
    seconds_left_ = 0;
    ui_->confirmBar->hide();
    model_.Open(*FindFactory(QStringLiteral("classico")));
    SetTesting(false);
    statusBar()->showMessage(UiText::tr("De volta ao Clássico."), kMessageMs);
}

bool CreatorWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == stage_ && event->type() == QEvent::Resize) {
        QMetaObject::invokeMethod(this, &CreatorWindow::PlaceScreenPicker, Qt::QueuedConnection);
    }
    if (event->type() != QEvent::KeyPress || !isActiveWindow() || QApplication::activeModalWidget()) {
        return QMainWindow::eventFilter(watched, event);
    }
    const auto* key = static_cast<QKeyEvent*>(event);
    const Qt::KeyboardModifiers mods = key->modifiers();
    if (key->key() == Qt::Key_Home && mods.testFlags(Qt::ControlModifier | Qt::AltModifier)) {
        Rescue();
        return true;
    }
    const QWidget* focus = QApplication::focusWidget();
    const bool typing = qobject_cast<const QLineEdit*>(focus);
    if (testing_ || typing) {
        // No teste as teclas são do DRAW; só o Tab precisa de ajuda, porque ele está dentro de outra janela.
        if (testing_ && !typing && key->key() == Qt::Key_Tab && mods == Qt::NoModifier) {
            shell_->ToggleImmersive();
            return true;
        }
        return QMainWindow::eventFilter(watched, event);
    }
    if (key->matches(QKeySequence::Undo)) {
        model_.Undo();
        return true;
    }
    if (key->matches(QKeySequence::Redo) || (key->key() == Qt::Key_Z && mods == (Qt::ControlModifier | Qt::ShiftModifier))) {
        model_.Redo();
        return true;
    }
    if (key->key() == Qt::Key_Delete && !model_.Piece().isEmpty()) {
        model_.RemovePiece(model_.Piece());
        return true;
    }
    if (key->matches(QKeySequence::Save)) {
        Save();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

} // namespace Draw::Creator
