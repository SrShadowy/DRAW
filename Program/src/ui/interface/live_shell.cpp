// Montagem: criar as zonas, repartir o espaço e devolver a geometria. O que reage ao ponteiro, ao
// teclado e aos painéis que abrem fica em live_shell_reveal.cpp.
#include "live_shell.hpp"

#include "../main_window/startmain.h"
#include "../common/ui_text.hpp"
#include "../tool_panels/tool_panel_widget.hpp"
#include "../tool_panels/tool_strip_widget.hpp"
#include "float_frame.hpp"
#include "panel_mover.hpp"
#include "piece_bank.hpp"
#include "small_pieces.hpp"
#include <QApplication>
#include <QPropertyAnimation>
#include <QToolButton>
#include <algorithm>
#include <memory>

namespace Draw::Zones {

namespace {

constexpr int kOverlayGapPx = 10;
constexpr int kSlideMs = 170;
constexpr int kAwayPollMs = 120;

constexpr std::array<ZoneId, 3> kTops{ZoneId::Top1, ZoneId::Top2, ZoneId::Top3};
constexpr std::array<ZoneId, 4> kColumnsFromOutside{ZoneId::Left1, ZoneId::Left2, ZoneId::Right1, ZoneId::Right2};

} // namespace

LiveShell* LiveShell::Install(StartMain& window) {
    // Antes de mexer em qualquer painel: a partir daqui as gravações repetem o arranjo que já existia.
    const auto shell_of_window = std::make_shared<QPointer<LiveShell>>();
    window.HandDockLayoutOver([shell_of_window]() {
        if (*shell_of_window) {
            (*shell_of_window)->ToggleImmersive();
        }
    });
    auto* bank = new PieceBank(window);
    auto* shell = new LiveShell(window, *bank);
    *shell_of_window = shell;
    window.setCentralWidget(shell);
    qApp->installEventFilter(shell);
    return shell;
}

LiveShell::LiveShell(StartMain& window, PieceBank& bank) : QWidget(&window), window_(window), bank_(bank) {
    setObjectName(QStringLiteral("zoneShell"));
    setMouseTracking(true);
    if (QWidget* canvas = bank_.CanvasSlot()) {
        canvas->setParent(this);
        canvas->show();
    }
    mover_ = new PanelMover(*this);
    WatchColorTabs();
    for (const ZoneId id : kAllZones) {
        const auto index = static_cast<size_t>(id);
        auto* frame = new ZoneFrame(id, bank_, this);
        frame->hide();
        frames_[index] = frame;
        ConnectFrame(*frame);
        slides_[index] = new QPropertyAnimation(frame, "geometry", this);
        slides_[index]->setDuration(kSlideMs);
        slides_[index]->setEasingCurve(QEasingCurve::OutCubic);
        connect(slides_[index], &QPropertyAnimation::finished, frame, [this, id, frame]() {
            if (Hides(id) && !IsOpen(id)) {
                frame->hide();
            }
        });
        connect(frame, &ZoneFrame::panelRequested, this, [this, id](const QString& piece, QWidget* anchor) {
            popup_zone_ = id;
            ShowPanel({piece}, anchor);
        });
        connect(frame, &ZoneFrame::overflowRequested, this, [this, id](const QStringList& pieces, QWidget* anchor) {
            popup_zone_ = id;
            ShowPanel(pieces, anchor);
        });
        QToolButton* handle = MakeBarButton(QString(), UiText::tr("Abrir %1").arg(ZoneName(id)), this);
        handle->setObjectName(QStringLiteral("zoneHandle"));
        handle->hide();
        connect(handle, &QToolButton::clicked, this, [this, id]() { SetOpen(id, true); });
        handles_[index] = handle;
    }
    connect(&bank_, &PieceBank::interfacePickRequested, this, &LiveShell::interfacePickRequested);
    connect(&bank_, &PieceBank::themeSwitchRequested, this, &LiveShell::themeSwitchRequested);
    connect(&bank_, &PieceBank::immersiveRequested, this, &LiveShell::ToggleImmersive);
    connect(&bank_, &PieceBank::panelAsked, this, &LiveShell::OpenAskedPanel);
    connect(&bank_, &PieceBank::piecesInUseChanged, this, &LiveShell::FollowTool);
    // A coluna das ferramentas cresce e encolhe com os favoritos. Na fila: ela precisa atualizar antes.
    connect(window_.GetToolPanelWidget()->GetToolStrip(), &ToolStripWidget::favoritesChanged, this,
            &LiveShell::Relayout, Qt::QueuedConnection);
    away_timer_.setInterval(kAwayPollMs);
    connect(&away_timer_, &QTimer::timeout, this, &LiveShell::CloseIfAway);
}

LiveShell::~LiveShell() {
    if (qApp) {
        qApp->removeEventFilter(this);
    }
}

void LiveShell::SetSpec(const InterfaceSpec& spec) {
    spec_ = spec;
    immersive_ = false;
    floats_hidden_ = false;
    Rebuild();
}

void LiveShell::SetEditing(bool editing) {
    editing_ = editing;
    open_.fill(false);
    ClosePanel();
    Relayout();
}

void LiveShell::ToggleImmersive() {
    immersive_ = !immersive_;
    floats_hidden_ = immersive_ && !LivesHidden();
    open_.fill(false);
    ClosePanel();
    Relayout();
    emit immersiveChanged(immersive_);
}

bool LiveShell::LivesHidden() const {
    return std::all_of(kAllZones.begin(), kAllZones.end(), [this](ZoneId id) {
        const ZoneSpec& zone = spec_.At(id);
        return !zone.on || zone.mode == ZoneMode::Edge || zone.mode == ZoneMode::Drawer;
    });
}

ZoneMode LiveShell::ModeOf(ZoneId id) const {
    if (!immersive_) {
        return spec_.At(id).ModeInUse();
    }
    // Numa interface que já vive nas bordas, o Tab faz o contrário: deixa tudo à vista.
    return LivesHidden() || spec_.At(id).pinned_in_immersive ? ZoneMode::Floating : ZoneMode::Edge;
}

bool LiveShell::Hides(ZoneId id) const {
    if (painting_hidden_) {
        return true;
    }
    const ZoneMode mode = ModeOf(id);
    return !editing_ && !moving_ && (mode == ZoneMode::Edge || mode == ZoneMode::Drawer);
}

bool LiveShell::TakesSpace(ZoneId id) const {
    return spec_.At(id).on && ModeOf(id) == ZoneMode::Fixed;
}

void LiveShell::Rebuild() {
    ClosePanel();
    mover_->Cancel();
    open_.fill(false);
    // Todas devolvem antes de alguma pegar: a peça pode ter mudado de zona.
    for (ZoneFrame* frame : frames_) {
        frame->Clear();
    }
    for (FloatFrame* frame : floats_) {
        frame->Clear();
    }
    bank_.PrepareFor(spec_);
    for (const ZoneId id : kAllZones) {
        const ZoneSpec& zone = spec_.At(id);
        if (zone.on) {
            frames_[static_cast<size_t>(id)]->SetContents(spec_);
        }
    }
    RebuildFloats();
    Relayout();
}

// Outra ferramenta: as barras trocam de peças. O que saltou do "»" volta antes, para ser contado de novo.
void LiveShell::FollowTool() {
    const QStringList left_over = frames_[static_cast<size_t>(popup_zone_)]->OverflowPieces();
    if (popup_ && !left_over.isEmpty() && popup_ids_ == left_over) {
        ClosePanel();
    }
    Relayout();
}

void LiveShell::Relayout() {
    for (const ZoneId id : kAllZones) {
        const bool drawer = ModeOf(id) == ZoneMode::Drawer;
        frames_[static_cast<size_t>(id)]->SetOverlay(!TakesSpace(id) && !drawer);
        frames_[static_cast<size_t>(id)]->SetPin(PinOf(id));
    }
    const auto thickness = [this]() {
        std::array<int, kZoneCount> all{};
        std::transform(frames_.begin(), frames_.end(), all.begin(), [](const ZoneFrame* frame) { return frame->Thickness(); });
        return all;
    };
    const auto before = thickness();
    PlaceZones();
    if (thickness() != before) {
        // Com a altura nova, os nomes das ferramentas saíram ou voltaram: a coluna pede outra largura.
        PlaceZones();
    }
    emit laidOut();
}

void LiveShell::PlaceZones() {
    targets_.fill(QRect());
    QRect free = rect();
    PlaceFixed(free);
    center_ = free;
    beside_rulers_ = BesideRulers();
    PlaceOverlayBars();
    PlaceOverlayColumns();
    ApplyGeometry(false);
}

void LiveShell::PlaceFixed(QRect& free) {
    const auto take_top = [&](ZoneId id) {
        const int height = std::min(frames_[static_cast<size_t>(id)]->Thickness(), free.height());
        targets_[static_cast<size_t>(id)] = QRect(free.left(), free.top(), free.width(), height);
        free.setTop(free.top() + height);
    };
    const auto take_bottom = [&]() {
        const auto index = static_cast<size_t>(ZoneId::Bottom);
        const int height = std::min(frames_[index]->Thickness(), free.height());
        targets_[index] = QRect(free.left(), free.bottom() - height + 1, free.width(), height);
        free.setBottom(free.bottom() - height);
    };
    for (const bool center_only : {false, true}) {
        for (const ZoneId id : kTops) {
            if (TakesSpace(id) && spec_.At(id).center_only == center_only) {
                take_top(id);
            }
        }
        if (TakesSpace(ZoneId::Bottom) && spec_.At(ZoneId::Bottom).center_only == center_only) {
            take_bottom();
        }
        if (center_only) {
            break;
        }
        for (const ZoneId id : kColumnsFromOutside) {
            if (!TakesSpace(id)) {
                continue;
            }
            const int width = std::min(frames_[static_cast<size_t>(id)]->Thickness(), free.width());
            const int left = IsLeftSide(id) ? free.left() : free.right() - width + 1;
            targets_[static_cast<size_t>(id)] = QRect(left, free.top(), width, free.height());
            if (IsLeftSide(id)) {
                free.setLeft(free.left() + width);
            } else {
                free.setRight(free.right() - width);
            }
        }
    }
}

void LiveShell::PlaceOverlayBars() {
    int top = beside_rulers_.top() + kOverlayGapPx;
    int bottom = beside_rulers_.bottom() - kOverlayGapPx;
    for (const ZoneId id : {ZoneId::Top1, ZoneId::Top2, ZoneId::Top3, ZoneId::Bottom, ZoneId::Float}) {
        if (!spec_.At(id).on || TakesSpace(id)) {
            continue;
        }
        const ZoneFrame& frame = *frames_[static_cast<size_t>(id)];
        const int room = std::max(1, beside_rulers_.width() - 2 * kOverlayGapPx);
        const int width = frame.Stretches() ? room : std::min(room, frame.WantedLength() + frame.FavoritesLength());
        const int height = frame.Thickness();
        const bool from_top = id != ZoneId::Bottom && id != ZoneId::Float;
        const int y = from_top ? top : bottom - height + 1;
        targets_[static_cast<size_t>(id)] = QRect(beside_rulers_.left() + (beside_rulers_.width() - width) / 2, y, width, height);
        if (from_top) {
            top += height + kOverlayGapPx;
        } else {
            bottom -= height + kOverlayGapPx;
        }
    }
}

void LiveShell::PlaceOverlayColumns() {
    int left = beside_rulers_.left();
    int right = beside_rulers_.right() + 1;
    const int top_bar = targets_[static_cast<size_t>(ZoneId::Top1)].bottom() + 1;
    const bool bar_on_top = spec_.At(ZoneId::Top1).on && !TakesSpace(ZoneId::Top1);
    const int top_limit = std::max(beside_rulers_.top(), bar_on_top ? top_bar : 0) + kOverlayGapPx;
    for (const ZoneId id : kColumnsFromOutside) {
        if (!spec_.At(id).on || TakesSpace(id)) {
            continue;
        }
        ZoneFrame& frame = *frames_[static_cast<size_t>(id)];
        const bool drawer = ModeOf(id) == ZoneMode::Drawer;
        const int gap = drawer ? 0 : kOverlayGapPx;
        const int width = std::min(frame.Thickness(), std::max(1, beside_rulers_.width() - 2 * gap));
        frame.resize(width, frame.height());   // a altura pedida depende da largura (ferramentas em grade)
        const int room = std::max(1, beside_rulers_.bottom() - kOverlayGapPx - top_limit);
        const int height = drawer ? beside_rulers_.height() : frame.LooseHeight(room);
        // Painéis: no meio do que há para eles, para as duas beiradas andarem igual.
        const int centered = frame.HoldsPanels() ? top_limit + (room - height) / 2
                                                 : beside_rulers_.top() + (beside_rulers_.height() - height) / 2;
        const int y = drawer ? beside_rulers_.top() : std::max(top_limit, centered);
        const int x = IsLeftSide(id) ? left + gap : right - gap - width;
        targets_[static_cast<size_t>(id)] = QRect(x, y, width, height);
        if (IsLeftSide(id)) {
            left += width + gap;
        } else {
            right -= width + gap;
        }
    }
}

QRect LiveShell::HiddenRect(ZoneId id) const {
    QRect area = targets_[static_cast<size_t>(id)];
    if (id == ZoneId::Bottom || id == ZoneId::Float) {
        area.moveTop(height());
    } else if (IsHorizontal(id)) {
        area.moveBottom(-1);
    } else if (IsLeftSide(id)) {
        area.moveRight(-1);
    } else {
        area.moveLeft(width());
    }
    return area;
}

void LiveShell::ApplyGeometry(bool animate) {
    if (QWidget* canvas = bank_.CanvasSlot()) {
        canvas->setGeometry(center_);
        canvas->lower();
    }
    for (const ZoneId id : kAllZones) {
        const auto index = static_cast<size_t>(id);
        ZoneFrame* frame = frames_[index];
        if (!spec_.At(id).on) {
            slides_[index]->stop();
            frame->hide();
            continue;
        }
        const bool hidden = Hides(id) && !open_[index];
        const QRect goal = hidden ? HiddenRect(id) : targets_[index];
        if (slides_[index]->state() == QAbstractAnimation::Running && slides_[index]->endValue().toRect() == goal) {
            continue;
        }
        slides_[index]->stop();
        if (animate && frame->geometry() != goal && (frame->isVisible() || !hidden)) {
            frame->show();
            slides_[index]->setStartValue(frame->geometry());
            slides_[index]->setEndValue(goal);
            slides_[index]->start();
        } else {
            frame->setGeometry(goal);
            frame->setVisible(!hidden);
        }
        frame->FitContents();
    }
    UpdateHandles();
    PlaceFloats();
}

QRect LiveShell::PieceRect(ZoneId id, int index) const {
    const ZoneFrame& frame = Frame(id);
    if (index < 0 || index >= static_cast<int>(frame.Pieces().size())) {
        return {};
    }
    const ZoneFrame::ShownPiece& piece = frame.Pieces()[static_cast<size_t>(index)];
    if (!piece.widget || !piece.shown) {
        return {};
    }
    const QRect in_shell(piece.widget->mapTo(this, QPoint(0, 0)), piece.widget->size());
    return in_shell.intersected(ZoneRect(id));
}

double LiveShell::FreeShare() const {
    const double whole = static_cast<double>(width()) * height();
    return whole > 0 ? static_cast<double>(center_.width()) * center_.height() / whole : 0;
}

void LiveShell::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    // As janelas separadas esperam a do DRAW. Na volta do laço: aqui ela ainda está aparecendo.
    QMetaObject::invokeMethod(this, &LiveShell::PlaceFloats, Qt::QueuedConnection);
}

void LiveShell::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    ClosePanel();
    Relayout();
}

void LiveShell::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange) {
        // Tema novo pode trazer letra maior. Na volta do laço: as peças ainda estão recebendo o estilo.
        QMetaObject::invokeMethod(this, &LiveShell::Relayout, Qt::QueuedConnection);
    }
}

} // namespace Draw::Zones
