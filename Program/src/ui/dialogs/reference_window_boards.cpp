// As abas da janela de referências: um quadro por aba, e só o aberto na memória.
#include "reference_window.h"
#include "ui_reference_window.h"

#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>
#include <algorithm>

namespace {

const QString kDockedKey = QStringLiteral("docked");
const QString kDetailKey = QStringLiteral("detail");
constexpr int kTabNamePx = 130;   // o nome comprido é cortado; inteiro, na dica

// O mínimo de uma QTabBar já conta as setas de rolar, e deixaria um vão entre uma aba só e o +.
class BoardTabs final : public QTabBar {
public:
    using QTabBar::QTabBar;
    QSize minimumSizeHint() const override { return {1, sizeHint().height()}; }
};

} // namespace

void reference_window::KeepBoardIn(const QString &folder)
{
    references_folder_ = folder;
    shelf_.emplace(folder);
    LoadBoard();
    RefreshTabs();
}

void reference_window::LoadBoard()
{
    const QString &file = shelf_->Boards()[shelf_->Active()].file;
    ForgetGestures();
    undo_.Clear();
    selected_ = -1;
    board_ = Draw::ReferenceBoard{};
    store_.emplace(shelf_->Folder(), file);
    Draw::ReferenceView view;
    (void)store_->Load(board_, view);   // sem arquivo ainda: quadro vazio, vista no lugar
    zoom_ = std::clamp(view.zoom, kMinZoom, kMaxZoom);
    rotation_deg_ = Draw::NormalizeReferenceAngle(view.rotation_deg);
    pan_ = view.pan;
    RefreshButtons();
    RepaintBoard();
}

void reference_window::SaveNow()
{
    save_timer_.stop();
    if (store_) {
        store_->Post(board_, Draw::ReferenceView{zoom_, rotation_deg_, pan_});
    }
}

void reference_window::OpenBoard(size_t index)
{
    if (!shelf_ || index >= shelf_->Boards().size() || index == shelf_->Active()) {
        return;
    }
    if (save_timer_.isActive()) {
        SaveNow();
    }
    shelf_->SetActive(index);
    LoadBoard();
    RefreshTabs();
}

void reference_window::NewBoard()
{
    if (shelf_) {
        OpenBoard(shelf_->Add());
    }
}

void reference_window::RenameBoard(size_t index, const QString &name)
{
    if (shelf_) {
        shelf_->Rename(index, name);
        RefreshTabs();
    }
}

void reference_window::RemoveBoard(size_t index)
{
    if (!shelf_ || index >= shelf_->Boards().size() || shelf_->Boards().size() == 1) {
        return;
    }
    const bool open = index == shelf_->Active();
    if (open) {
        save_timer_.stop();   // gravar agora traria de volta o arquivo que vai sair
    }
    shelf_->Remove(index);
    if (open) {
        LoadBoard();
    }
    RefreshTabs();
}

void reference_window::BuildTabs()
{
    tabs_ = new BoardTabs(ui->header);
    tabs_->setObjectName(QStringLiteral("referenceTabs"));
    tabs_->setDrawBase(false);
    tabs_->setExpanding(false);
    tabs_->setMovable(true);
    tabs_->setElideMode(Qt::ElideNone);
    tabs_->setFocusPolicy(Qt::NoFocus);
    tabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    tabs_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    btn_new_board_ = new QToolButton(ui->header);
    btn_new_board_->setObjectName(QStringLiteral("btnNewBoard"));
    btn_new_board_->setFocusPolicy(Qt::NoFocus);
    btn_new_board_->setToolTip(Draw::UiText::tr("Novo quadro de referências"));
    ui->headerLayout->insertWidget(0, tabs_);
    ui->headerLayout->insertWidget(1, btn_new_board_);
    connect(btn_new_board_, &QToolButton::clicked, this, &reference_window::NewBoard);
    connect(tabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (index >= 0) {
            OpenBoard(static_cast<size_t>(index));
        }
    });
    connect(tabs_, &QTabBar::tabMoved, this, [this](int from, int to) {
        shelf_->Move(static_cast<size_t>(from), static_cast<size_t>(to));
    });
    connect(tabs_, &QTabBar::tabBarDoubleClicked, this, &reference_window::AskNewName);
    connect(tabs_, &QTabBar::customContextMenuRequested, this, &reference_window::ShowTabMenu);
    RefreshTabs();
}

void reference_window::RefreshTabs()
{
    const QSignalBlocker quiet(tabs_);
    tabs_->setVisible(shelf_.has_value());
    btn_new_board_->setVisible(shelf_.has_value());
    if (!shelf_) {
        return;
    }
    const auto &boards = shelf_->Boards();
    const int count = static_cast<int>(boards.size());
    while (tabs_->count() > count) {
        tabs_->removeTab(tabs_->count() - 1);
    }
    for (int i = 0; i < count; ++i) {
        if (i >= tabs_->count()) {
            tabs_->addTab(QString());
        }
        const QString &name = boards[static_cast<size_t>(i)].name;
        QString shown = tabs_->fontMetrics().elidedText(name, Qt::ElideRight, kTabNamePx);
        shown.replace('&', QStringLiteral("&&"));   // sozinho, viraria atalho de teclado
        tabs_->setTabText(i, shown);
        tabs_->setTabToolTip(i, name.toHtmlEscaped());
    }
    // Já na largura final, e vindo da primeira: senão as abas param roladas demais, com um vazio no fim.
    ui->headerLayout->activate();
    tabs_->setCurrentIndex(0);
    tabs_->setCurrentIndex(static_cast<int>(shelf_->Active()));
}

void reference_window::ShowTabMenu(const QPoint &pos)
{
    const int index = tabs_->tabAt(pos);
    if (index < 0) {
        return;
    }
    QMenu menu(this);
    const QAction *rename = menu.addAction(Draw::UiText::tr("Renomear quadro..."));
    QAction *remove = menu.addAction(Draw::UiText::tr("Apagar quadro..."));
    remove->setEnabled(tabs_->count() > 1);
    const QAction *chosen = menu.exec(tabs_->mapToGlobal(pos));
    if (chosen == rename) {
        AskNewName(index);
    } else if (chosen && chosen == remove) {
        AskRemoveBoard(index);
    }
}

void reference_window::AskNewName(int index)
{
    if (!shelf_ || index < 0) {
        return;
    }
    const auto board = static_cast<size_t>(index);
    bool ok = false;
    const QString name = QInputDialog::getText(this, Draw::UiText::tr("Renomear quadro"), Draw::UiText::tr("Nome do quadro:"),
                                               QLineEdit::Normal, shelf_->Boards()[board].name, &ok);
    if (ok) {
        RenameBoard(board, name);
    }
}

void reference_window::AskRemoveBoard(int index)
{
    const auto board = static_cast<size_t>(index);
    const auto answer = QMessageBox::question(
        this, Draw::UiText::tr("Apagar quadro"),
        Draw::UiText::tr("Apagar o quadro \"%1\" e as imagens dele? Os arquivos originais no computador não mudam, "
                         "mas o quadro não volta.").arg(shelf_->Boards()[board].name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        RemoveBoard(board);
    }
}

void reference_window::OfferDock(QWidget &host, Draw::CanvasWidget &canvas)
{
    host_ = &host;
    canvas_ = &canvas;
    dock_ = new Draw::ReferenceDock(*this, *ui->header, *ui->imageView, host, canvas);
    const QJsonObject saved = shelf_ ? shelf_->Window() : QJsonObject();
    dock_->SetPlace(Draw::ReferenceDock::Place::FromJson(saved));
    connect(canvas_, &Draw::CanvasWidget::viewportChanged, this, &reference_window::FollowTones);
    ui->btnTones->show();
    FollowTones();
    connect(dock_, &Draw::ReferenceDock::placeChanged, this, &reference_window::RememberPlaces);
    if (saved[kDockedKey].toBool(true)) {
        dock_->Attach();
    }
    RefreshDockButtons();
}

void reference_window::RememberPlaces()
{
    if (!shelf_) {
        return;
    }
    QJsonObject window = dock_->Where().ToJson();
    window[kDockedKey] = dock_->Attached();
    window[kDetailKey] = detail_dock_ ? QJsonValue(detail_dock_->Where().ToJson()) : shelf_->Window()[kDetailKey];
    shelf_->SetWindow(window);
}

void reference_window::SetDocked(bool on)
{
    if (!dock_ || on == dock_->Attached()) {
        return;
    }
    if (on) {
        dock_->Attach();
    } else {
        dock_->Detach();
    }
    RefreshDockButtons();
    emit dock_->placeChanged();
}
