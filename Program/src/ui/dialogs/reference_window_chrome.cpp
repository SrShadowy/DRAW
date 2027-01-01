// Botões, menus e estilo da janela de referências.
#include "reference_window.h"
#include "ui_reference_window.h"

#include "../common/stroke_icon.hpp"
#include "../common/ui_text.hpp"
#include "../theme/live_theme.hpp"
#include "../canvas/canvas_widget.hpp"
#include "../references/reference_desk.hpp"
#include "../theme/theme.hpp"
#include <QAbstractButton>
#include <QAction>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>

namespace {

constexpr int kIconPx = 18;
constexpr int kButtonPx = 32;
constexpr double kScribbleReachPx = 6;   // folga para acertar um risco com o botão direito

// Traços numa caixa de 24 × 24 (StrokeIcon).
constexpr char kPlusStroke[] = "M12 5v14M5 12h14";
constexpr char kLibraryStroke[] = "M4 5h5v15H4zM9 5h5v15H9zM15 6l4-1 3 14-4 1z";
constexpr char kUndoStroke[] = "M9 7l-5 5 5 5M4 12h11a4 4 0 0 1 0 8";
constexpr char kArrangeStroke[] = "M4 4h9v7H4zM16 4h4v7h-4zM4 14h4v6H4zM11 14h9v6h-9z";
constexpr char kFitStroke[] = "M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5";
constexpr char kPickStroke[] = "M14 6l4 4M12 8l4 4-8 8H4v-4zM15 5l1.5-1.5a2.1 2.1 0 0 1 3 0l1 1a2.1 2.1 0 0 1 0 3L19 9z";
constexpr char kNoteStroke[] = "M5 4h14v10l-5 6H5zM19 14h-5v6M8 8h8M8 12h5";
constexpr int kFullToolbarPx = 400;
constexpr char kDetailStroke[] = "M10.5 4a6.5 6.5 0 1 1 0 13a6.5 6.5 0 0 1 0-13M15.5 15.5L21 21M10.5 8v5M8 10.5h5";
constexpr char kWholeDeskStroke[] = "M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5M8 9h8v6H8z";
constexpr char kTonesStroke[] = "M12 4a8 8 0 1 0 0 16a8 8 0 0 0 0-16M12 4v16M12 8h6M12 12h8M12 16h6";
constexpr char kEyeStroke[] = "M2 12c3-5 6.5-7 10-7s7 2 10 7c-3 5-6.5 7-10 7s-7-2-10-7zM12 9a3 3 0 1 0 0 6a3 3 0 0 0 0-6";
constexpr char kScribbleStroke[] = "M3 17c3-9 6-11 7-9s-3 9-1 10 4-8 6-8 0 6 2 6 2-2 4-3";
constexpr char kPinStroke[] = "M9 4h6l-1 6 3 3H7l3-3zM12 13v7";
constexpr char kCloseStroke[] = "M6 6l12 12M18 6L6 18";
constexpr char kOwnWindowStroke[] = "M14 4h6v6M20 4l-9 9M18 14v6H4V6h6";
constexpr char kCornerStroke[] = "M3 5h18v14H3zM12 5v7h9";

QString WindowStyle(bool docked)
{
    const Draw::ThemePalette &c = Draw::Theme::Active().colors;
    const QString frame = docked ? QStringLiteral("#reference_window { background: transparent; border: none; }") : QString();
    const QString buttons = QStringLiteral(
        "#header, #header QTabBar { background: transparent; border: none; }"
        "#reference_window QPushButton, #header QToolButton { background: transparent; color: %1; border: none;"
        " border-radius: 8px; padding: 0; min-width: %5px; min-height: %5px; max-height: %5px; font-weight: 600; }"
        "#reference_window QPushButton:hover, #header QToolButton:hover { background: %2; }"
        "#reference_window QPushButton:checked { background: %3; }"
        "#reference_window QPushButton:disabled { color: %4; }"
        "#reference_window QPushButton::menu-indicator { image: none; width: 0; }")
        .arg(c.text.primary, c.surface.control_hover, c.brand.primary_soft_bg, c.text.disabled).arg(kButtonPx);
    const QString bar = QStringLiteral(
        "#toolBar { background: %1; border: 1px solid %2; border-radius: 11px; }"
        "#reference_window #btnAdd { background: %3; color: %4; padding: 0 6px; }"
        "#reference_window #btnAdd:hover { background: %5; }")
        .arg(c.surface.window, c.border.standard, c.brand.primary_action, c.text.on_accent, c.brand.primary_action_hover);
    const QString tabs = QStringLiteral(
        "#referenceTabs::tab { background: transparent; color: %1; border: none; border-radius: 8px;"
        " padding: 7px 12px; margin: 0 2px 0 0; font-weight: 600; min-width: 0; }"
        "#referenceTabs::tear { width: 0; border: none; image: none; }"
        "#referenceTabs QToolButton { min-width: 18px; max-width: 18px; }"
        "#referenceTabs::tab:selected { background: %2; color: %3; border: none; }"
        "#referenceTabs::tab:hover:!selected { background: %4; }")
        .arg(c.text.secondary, c.brand.primary_soft_bg, Draw::LiveTheme::TextOnSoftFill(Draw::Theme::Active()),
             c.surface.control_hover);
    return frame + buttons + bar + tabs;
}

void Dress(QAbstractButton &button, const char *stroke)
{
    button.setIcon(Draw::ThemedStrokeIcon(QLatin1String(stroke)));
    button.setIconSize(QSize(kIconPx, kIconPx));
    if (button.text().isEmpty()) {
        button.setAccessibleName(button.toolTip());
    }
}

} // namespace

void reference_window::DressButtons()
{
    Dress(*ui->btnReferenceLibrary, kLibraryStroke);
    Dress(*ui->btnUndo, kUndoStroke);
    Dress(*ui->btnArrange, kArrangeStroke);
    Dress(*ui->btnFit, kFitStroke);
    Dress(*ui->btnPick, kPickStroke);
    Dress(*ui->btnNote, kNoteStroke);
    Dress(*ui->btnScribble, kScribbleStroke);
    Dress(*ui->btnDetail, kDetailStroke);
    Dress(*ui->btnDesk, kEyeStroke);
    ui->btnDesk->hide();
    Dress(*ui->btnWholeDesk, kWholeDeskStroke);
    ui->btnWholeDesk->hide();
    Dress(*ui->btnTones, kTonesStroke);
    ui->btnTones->hide();   // só com um desenho ao lado
    Dress(*ui->btnKeepOpen, kPinStroke);
    Dress(*ui->btnClose, kCloseStroke);
    Dress(*ui->btnDock, kOwnWindowStroke);
    Dress(*btn_new_board_, kPlusStroke);
    Dress(*ui->btnAdd, kPlusStroke);
    add_text_ = ui->btnAdd->text();
    ui->btnAdd->setIcon(Draw::LiveTheme::Icon([] {
        return Draw::StrokeIcon(QLatin1String(kPlusStroke), QColor(Draw::Theme::Active().colors.text.on_accent), kIconPx);
    }));
    auto *add = new QMenu(ui->btnAdd);
    add->addAction(Draw::UiText::tr("Abrir imagens..."), this, &reference_window::OpenImages);
    add->addAction(Draw::UiText::tr("Colar"), this, &reference_window::PasteFromClipboard);
    ui->btnAdd->setMenu(add);
    ui->toolBar->setAttribute(Qt::WA_NoMousePropagation);   // um clique na barra não é no quadro
    ui->toolBar->setCursor(Qt::ArrowCursor);
    Draw::LiveTheme::Style(*this, [this]() { return WindowStyle(IsDocked()); });
    Draw::LiveTheme::OnChange(*this, [this]() { RepaintBoard(); });
    RefreshDockButtons();
}

void reference_window::ConnectButtons()
{
    connect(ui->btnFit, &QPushButton::clicked, this, &reference_window::FitToView);
    connect(ui->btnArrange, &QPushButton::clicked, this, &reference_window::ArrangeImages);
    connect(ui->btnUndo, &QPushButton::clicked, this, &reference_window::Undo);
    connect(ui->btnDetail, &QPushButton::toggled, this, &reference_window::ShowDetail);
    connect(ui->btnWholeDesk, &QPushButton::clicked, this, [this]() { desk_->LookAtAll(); });
    connect(ui->btnTones, &QPushButton::toggled, this, [this](bool on) { canvas_->SetTonesView(on); });
    connect(ui->btnDesk, &QPushButton::toggled, this, [this](bool on) { desk_->SetShown(on); });
    connect(ui->btnNote, &QPushButton::clicked, this, &reference_window::AddNote);
    connect(ui->btnScribble, &QPushButton::toggled, this,
            [this](bool on) { SetMode(on ? Mode::Scribble : Mode::None); });
    connect(ui->btnReferenceLibrary, &QPushButton::clicked, this, &reference_window::OpenLibrary);
    connect(ui->btnClose, &QPushButton::clicked, this, &QWidget::close);
    connect(ui->btnPick, &QPushButton::toggled, this, [this](bool on) {
        SetPickMode(on);
        emit pickModeChosen(on);
    });
    connect(ui->btnDock, &QPushButton::clicked, this, [this]() { SetDocked(!IsDocked()); });
    connect(ui->btnKeepOpen, &QPushButton::toggled, this, [this](bool on) { dock_->SetKeepOpen(on); });
}

void reference_window::RefreshButtons()
{
    ui->btnUndo->setEnabled(undo_.CanUndo());
    ui->btnArrange->setEnabled(!board_.Empty());
    ui->btnFit->setEnabled(!board_.Empty());
}

void reference_window::RefreshDockButtons()
{
    const bool docked = IsDocked();
    ui->btnDock->setVisible(dock_ != nullptr);
    ui->btnDock->setIcon(Draw::ThemedStrokeIcon(QLatin1String(docked ? kOwnWindowStroke : kCornerStroke)));
    ui->btnDock->setToolTip(docked ? Draw::UiText::tr("Abrir numa janela separada (dá para levar a outro monitor)")
                                   : Draw::UiText::tr("Prender num canto do desenho"));
    ui->btnKeepOpen->setVisible(docked);
    ui->btnClose->setVisible(docked);   // solta, o sistema já põe o × dele
    if (dock_) {
        const QSignalBlocker quiet(ui->btnKeepOpen);
        ui->btnKeepOpen->setChecked(dock_->Where().keep_open);
    }
    Draw::LiveTheme::Style(*this, [this]() { return WindowStyle(IsDocked()); });
}

void reference_window::ShowBoardMenu(const QPoint &pos, const QPoint &global)
{
    QMenu menu(this);
    if (const int scribble = board_.ScribbleNear(BoardPointAt(pos), kScribbleReachPx / zoom_); scribble >= 0) {
        menu.addAction(Draw::UiText::tr("Apagar este risco"), this, [this, scribble]() {
            undo_.Keep(board_);
            board_.RemoveScribble(static_cast<size_t>(scribble));
            RefreshButtons();
            BoardChanged();
        });
    }
    if (!board_.Scribbles().empty()) {
        menu.addAction(Draw::UiText::tr("Apagar todos os riscos"), this, [this]() {
            undo_.Keep(board_);
            board_.ClearScribbles();
            RefreshButtons();
            BoardChanged();
        });
        menu.addSeparator();
    }
    menu.addAction(Draw::UiText::tr("Abrir imagens..."), this, &reference_window::OpenImages);
    menu.addAction(Draw::UiText::tr("Colar"), this, &reference_window::PasteFromClipboard);
    menu.addSeparator();
    menu.addAction(Draw::UiText::tr("Desfazer"), this, &reference_window::Undo)->setEnabled(undo_.CanUndo());
    menu.addAction(Draw::UiText::tr("Refazer"), this, &reference_window::Redo)->setEnabled(undo_.CanRedo());
    menu.addSeparator();
    menu.addAction(Draw::UiText::tr("Ver tudo"), this, &reference_window::FitToView);
    menu.addAction(Draw::UiText::tr("Tamanho real (100%)"), this, &reference_window::ResetViewToActualSize);
    menu.addAction(Draw::UiText::tr("Aproximar"), this, [this]() { ZoomAt(ViewCenter(), kZoomStep); });
    menu.addAction(Draw::UiText::tr("Afastar"), this, [this]() { ZoomAt(ViewCenter(), 1 / kZoomStep); });
    menu.addSeparator();
    const QString turn = selected_ >= 0 ? Draw::UiText::tr("Girar a imagem para a esquerda")
                                        : Draw::UiText::tr("Girar o quadro para a esquerda");
    const QString turn_back = selected_ >= 0 ? Draw::UiText::tr("Girar a imagem para a direita")
                                             : Draw::UiText::tr("Girar o quadro para a direita");
    menu.addAction(turn, this, [this]() { RotateSelectedOrBoard(-kRotationStepDeg); });
    menu.addAction(turn_back, this, [this]() { RotateSelectedOrBoard(kRotationStepDeg); });
    menu.addSeparator();
    menu.addAction(Draw::UiText::tr("Tirar a imagem"), this, &reference_window::RemoveSelectedImage)
        ->setEnabled(selected_ >= 0);
    menu.exec(global);
}

// Estreita, o "Adicionar" fica só com o ícone, para todos os botões caberem.
void reference_window::FitToolbar()
{
    ui->btnAdd->setText(width() < kFullToolbarPx ? QString() : add_text_);
}

void reference_window::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    FitToolbar();
}

void reference_window::paintEvent(QPaintEvent *)
{
    if (IsDocked()) {
        Draw::PaintDockFrame(*this);
        return;
    }
    QPainter(this).fillRect(rect(), QColor(Draw::Theme::Active().colors.surface.window));
}
