// O arranjo que o usuário faz com a janela aberta: mudar painel de lugar, soltar, juntar em abas e
// mudar tamanhos. Cada gesto troca a InterfaceSpec e avisa por arrangementChanged; quem grava é o
// interface_startup.
#include "live_shell.hpp"

#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "drop_map.hpp"
#include "float_frame.hpp"
#include "panel_mover.hpp"
#include "piece_bank.hpp"
#include <QGuiApplication>
#include <QMenu>
#include <QScreen>
#include <QTabBar>
#include <QTimer>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kNewColumnPx = 300;
constexpr QSize kLooseSize(300, 360);      // painel que era só um botão ainda não tem tamanho
constexpr int kLooseOffsetPx = 24;         // solta pelo botão: um pouco para dentro do desenho
constexpr int kKeepVisiblePx = 60;

bool HasContent(const ZoneSpec& zone) {
    return std::any_of(zone.pieces.begin(), zone.pieces.end(), [](const QString& id) { return !IsSpacer(id); });
}

} // namespace

void LiveShell::ConnectFrame(ZoneFrame& frame) {
    const ZoneId id = frame.Id();
    connect(&frame, &ZoneFrame::gripMade, this, &LiveShell::WatchPanel);
    connect(&frame, &ZoneFrame::floatRequested, this, &LiveShell::FloatFromButton);
    connect(&frame, &ZoneFrame::closeRequested, this, &LiveShell::ClosePanelAt, Qt::QueuedConnection);
    connect(&frame, &ZoneFrame::menuRequested, this, &LiveShell::OfferPanelMenu);
    connect(&frame, &ZoneFrame::heightsChanged, this, &LiveShell::KeepHeights);
    connect(&frame, &ZoneFrame::widthDragged, this, [this, id](int px) { ResizeColumn(id, px); });
    connect(&frame, &ZoneFrame::heightDragged, this, [this, id](int px) { ResizeLooseColumn(id, px); });
    connect(&frame, &ZoneFrame::pinToggled, this, [this, id]() { TogglePin(id); });
    connect(&frame, &ZoneFrame::widthSettled, this, &LiveShell::arrangementChanged);
}

void LiveShell::WatchPanel(QWidget* grip, const QString& id) {
    mover_->Watch(grip, [id](const QPoint&) { return QStringList{id}; });
}

// Puxar uma aba de dentro da Cor tira o painel de lá; pela da Roda, vai a Cor inteira. Ao longo da
// fileira, troca a ordem.
void LiveShell::WatchColorTabs() {
    QTabBar* bar = bank_.ColorTabBar();
    if (bar) {
        mover_->Watch(bar, [this, bar](const QPoint& pos) {
            const QString id = bank_.PieceOfColorTab(bar->tabAt(pos));
            return id.isEmpty() ? QStringList() : QStringList{id};
        });
    }
}

void LiveShell::Arrange(InterfaceSpec next) {
    for (size_t i = 0; i < next.zones.size(); ++i) {
        // Coluna que ficou vazia sai da frente do desenho; volta ao receber outro painel.
        if (HasContent(spec_.zones[i]) && !HasContent(next.zones[i])) {
            next.zones[i].on = false;
        }
    }
    if (next == spec_) {
        return;
    }
    spec_ = std::move(next);
    const auto open = open_;
    Rebuild();
    open_ = open;
    ApplyGeometry(false);
    emit arrangementChanged();
}

void LiveShell::DropPanels(const QStringList& ids, const DropTarget& target) {
    if (ids.isEmpty() || ids.contains(target.neighbour)) {
        return;
    }
    InterfaceSpec next = spec_;
    if (target.kind == DropTarget::Kind::Zone) {
        ZoneSpec& zone = next.At(target.zone);
        if (!zone.on && !IsHorizontal(target.zone)) {
            zone.size = std::max(zone.size, kNewColumnPx);   // estreita, mostraria só o botão do painel
            zone.mode = ZoneMode::Fixed;
            zone.pinned = false;
        }
        next.PlaceAll(ids, target.zone, target.at);
    } else {
        QString neighbour = target.neighbour;
        for (const QString& id : ids) {
            const bool after = target.after || neighbour != target.neighbour;
            if (target.kind == DropTarget::Kind::Tab) {
                next.PlaceInTab(id, neighbour);
            } else if (target.kind == DropTarget::Kind::TabRow) {
                next.PlaceBesideTab(id, neighbour, after);
            } else if (target.kind == DropTarget::Kind::Color) {
                next.PlaceInColor(id, neighbour, after);
            } else {
                next.PlaceInFloating(id, neighbour, after);
            }
            neighbour = id;
        }
    }
    Arrange(std::move(next));
    const bool in_color = target.kind == DropTarget::Kind::Color;
    if (in_color) {
        bank_.ShowColorTab(ids.back());
    }
    const int zone = spec_.IndexOfZoneWith(in_color ? ColorTabPieces().front() : ids.front());
    if (zone >= 0 && Hides(static_cast<ZoneId>(zone))) {
        SetOpen(static_cast<ZoneId>(zone), true);   // mostra onde ele foi parar antes de se recolher
    }
}

void LiveShell::FloatPanels(const QStringList& ids, const QRect& rect, bool own_window) {
    if (ids.isEmpty()) {
        return;
    }
    InterfaceSpec next = spec_;
    next.Float(ids, rect, own_window);
    floats_hidden_ = false;   // recolhidas pelo Tab, a que acabou de nascer sumiria
    Arrange(std::move(next));
}

void LiveShell::ReturnPanels(const QStringList& ids) {
    InterfaceSpec next = spec_;
    next.ReturnHome(ids);
    Arrange(std::move(next));
}

QRect LiveShell::PanelsRect(const QStringList& ids) const {
    for (const FloatFrame* frame : floats_) {
        if (frame->Ids() == ids && !frame->OwnWindow()) {
            return frame->geometry();
        }
    }
    const QString id = ids.value(0);
    const auto rect_of = [this](const QWidget* box) { return QRect(box->mapTo(this, QPoint(0, 0)), box->size()); };
    const auto pick = [&](const std::vector<ZoneFrame::ShownPiece>& pieces) -> const QWidget* {
        for (const ZoneFrame::ShownPiece& piece : pieces) {
            if (piece.id == id && !piece.as_button) {
                return piece.widget;
            }
        }
        return nullptr;
    };
    const QWidget* box = nullptr;
    for (const ZoneFrame* frame : frames_) {
        box = box ? box : pick(frame->Pieces());
    }
    for (const FloatFrame* frame : floats_) {
        box = box || frame->OwnWindow() ? box : pick(frame->Pieces());
    }
    if (box && isAncestorOf(box)) {
        const QRect rect = rect_of(box);
        return {rect.topLeft(), rect.size().boundedTo(QSize(size().width() / 2, size().height() * 2 / 3))};
    }
    return {center_.center() - QPoint(kLooseSize.width() / 2, kLooseSize.height() / 2), kLooseSize};
}

// O botão do cabeçalho: solta ao lado de onde o painel estava, já por cima do desenho.
void LiveShell::FloatFromButton(const QString& id) {
    QRect rect = PanelsRect({id});
    rect.moveLeft(std::clamp(rect.left(), center_.left() + kLooseOffsetPx,
                             std::max(center_.left() + kLooseOffsetPx, center_.right() - rect.width() - kLooseOffsetPx)));
    rect.moveTop(std::max(rect.top(), center_.top() + kLooseOffsetPx));
    QTimer::singleShot(0, this, [this, id, rect]() { FloatPanels({id}, rect, false); });
}

void LiveShell::OfferPanelMenu(const QString& id, const QPoint& global_pos) {
    QMenu menu(this);
    const bool loose = spec_.IndexOfFloatingWith(id) >= 0;
    const auto add = [&](const QString& text, auto action) {
        // Na volta do laço: o nome clicado é desmontado pela mudança.
        connect(menu.addAction(text), &QAction::triggered, this, action, Qt::QueuedConnection);
    };
    add(UiText::tr("Soltar por cima do desenho"), [this, id]() { FloatFromButton(id); });
    add(UiText::tr("Abrir numa janela separada"), [this, id]() {
        const QRect rect = PanelsRect({id});
        FloatPanels({id}, QRect(mapToGlobal(rect.topLeft()), rect.size()), true);
    });
    if (loose) {
        add(UiText::tr("Devolver para o lugar"), [this, id]() { ReturnPanels({id}); });
    }
    menu.addSeparator();
    add(UiText::tr("Tirar daqui (volta pelo menu Painéis)"), [this, id]() { ClosePanelAt(id); });
    menu.exec(global_pos);
}

// Fechado, ele guarda a casa: reabrir pelo menu Painéis o devolve para onde estava.
void LiveShell::ClosePanelAt(const QString& id) {
    InterfaceSpec next = spec_;
    if (const int zone = spec_.IndexOfZoneWith(id); zone >= 0) {
        next.homes[id] = static_cast<ZoneId>(zone);
        closed_at_[id] = static_cast<int>(spec_.zones[static_cast<size_t>(zone)].pieces.indexOf(id));
    }
    next.Remove(id);
    Arrange(std::move(next));
}

void LiveShell::ReopenPanel(const QString& id) {
    InterfaceSpec next = spec_;
    next.Place(id, spec_.homes.value(id), closed_at_.value(id, -1));
    Arrange(std::move(next));
}

void LiveShell::ResizeColumn(ZoneId id, int px) {
    ZoneSpec& zone = spec_.At(id);
    const int before = zone.size;
    zone.size = std::clamp(px, kMinColumnPx, kMaxColumnPx);
    if (zone.size == before) {
        return;
    }
    if ((before < kNarrowColumnPx) != (zone.size < kNarrowColumnPx)) {
        const auto open = open_;   // painéis viram botões, ou o contrário
        Rebuild();
        open_ = open;
        ApplyGeometry(false);
        return;
    }
    frames_[static_cast<size_t>(id)]->SetSize(zone.size);
    Relayout();
}

void LiveShell::ResizeLooseColumn(ZoneId id, int px) {
    // Até onde ela consegue ir: acima disso a beirada pararia e a conta continuaria correndo.
    const int height = std::clamp(px, kMinLooseColumnHeightPx, std::max(kMinLooseColumnHeightPx, center_.height()));
    if (spec_.At(id).height == height) {
        return;
    }
    spec_.At(id).height = height;
    frames_[static_cast<size_t>(id)]->SetColumnHeight(height);
    Relayout();
}

void LiveShell::KeepHeights(const PanelHeights& heights) {
    for (auto height = heights.px.begin(); height != heights.px.end(); ++height) {
        spec_.panel_heights[height.key()] = height.value();
        spec_.firm_heights.remove(height.key());
    }
    spec_.firm_heights.unite(heights.firm);
    emit arrangementChanged();
}

void LiveShell::SetMoving(bool moving) {
    moving_ = moving;
    ApplyGeometry(true);
}

FloatFrame* LiveShell::MakeFloat(bool own_window) {
    auto* frame = new FloatFrame(bank_, own_window, own_window ? static_cast<QWidget*>(&window_) : this);
    connect(frame, &FloatFrame::gripMade, this, &LiveShell::WatchPanel);
    connect(frame, &FloatFrame::closeRequested, this, &LiveShell::ClosePanelAt, Qt::QueuedConnection);
    connect(frame, &FloatFrame::menuRequested, this, &LiveShell::OfferPanelMenu);
    connect(frame, &FloatFrame::heightsChanged, this, &LiveShell::KeepHeights);
    connect(frame, &FloatFrame::floatRequested, this, &LiveShell::FloatFromButton);
    connect(frame, &FloatFrame::placeChanged, this, [this, frame](const QRect& rect) {
        const int index = spec_.IndexOfFloatingWith(frame->Ids().value(0));
        if (index >= 0 && spec_.floating[static_cast<size_t>(index)].rect != rect) {
            spec_.floating[static_cast<size_t>(index)].rect = rect;
            emit arrangementChanged();
        }
    });
    connect(frame, &FloatFrame::windowToggled, this, [this, frame]() {
        FloatPanels(frame->Ids(), QRect(mapToGlobal(frame->pos()), frame->size()), true);
    }, Qt::QueuedConnection);
    connect(frame, &FloatFrame::returnRequested, this, [this, frame]() { ReturnPanels(frame->Ids()); },
            Qt::QueuedConnection);
    if (QWidget* bar = frame->findChild<QWidget*>(QStringLiteral("floatBar"))) {
        mover_->Watch(bar, [frame](const QPoint&) { return frame->Ids(); });
    }
    return frame;
}

// Aproveita a janelinha que já existe: refazer uma janela do sistema a tiraria do lugar.
void LiveShell::RebuildFloats() {
    std::vector<FloatFrame*> old = std::exchange(floats_, {});
    for (const FloatingGroup& group : spec_.floating) {
        const bool own_window = group.own_window && !floats_inside_;
        const auto match = std::find_if(old.begin(), old.end(), [&](const FloatFrame* frame) {
            return frame && frame->OwnWindow() == own_window &&
                   std::any_of(group.pieces.begin(), group.pieces.end(), [frame](const QString& id) {
                       return frame->property(kGroupProperty).toStringList().contains(id);
                   });
        });
        FloatFrame* frame = match != old.end() ? std::exchange(*match, nullptr) : MakeFloat(own_window);
        const bool fresh = !frame->property(kGroupProperty).isValid();
        frame->setProperty(kGroupProperty, group.pieces);
        frame->SetContents(group, spec_);
        if (own_window && fresh) {
            PlaceOwnWindow(*frame, group.rect);
        }
        floats_.push_back(frame);
    }
    for (FloatFrame* frame : old) {
        if (frame) {
            frame->hide();
            frame->deleteLater();
        }
    }
}

void LiveShell::PlaceOwnWindow(FloatFrame& frame, const QRect& rect) const {
    // O monitor em que ela estava pode não existir mais.
    const bool on_screen = QGuiApplication::screenAt(rect.center()) != nullptr;
    const QPoint fallback = mapToGlobal(center_.topLeft()) + QPoint(kLooseOffsetPx, kLooseOffsetPx);
    frame.PlaceAt(QRect(on_screen ? rect.topLeft() : fallback, rect.size()));
}

void LiveShell::PlaceFloats() {
    for (size_t i = 0; i < floats_.size() && i < spec_.floating.size(); ++i) {
        FloatFrame& frame = *floats_[i];
        if (frame.OwnWindow()) {
            frame.setVisible(isVisible() || frame.isVisible());
            continue;
        }
        // Guardado como estava; aqui só se garante que dá para pegá-la numa janela menor.
        QRect rect = spec_.floating[i].rect;
        rect.setSize(rect.size().boundedTo(size()).expandedTo(frame.minimumSize()));
        rect.moveLeft(std::clamp(rect.left(), kKeepVisiblePx - rect.width(), std::max(0, width() - kKeepVisiblePx)));
        rect.moveTop(std::clamp(rect.top(), 0, std::max(0, height() - kKeepVisiblePx)));
        frame.PlaceAt(rect);
        frame.setVisible(!floats_hidden_ && !painting_hidden_);
        frame.raise();
    }
    if (popup_) {
        popup_->raise();   // o painel que acabou de abrir fica acima das janelinhas
    }
}

void LiveShell::BringFloatForward(const QWidget& touched) {
    const auto found = std::find_if(floats_.begin(), floats_.end(), [&touched](const FloatFrame* frame) {
        return !frame->OwnWindow() && frame->isAncestorOf(&touched);
    });
    if (found == floats_.end() || found + 1 == floats_.end()) {
        return;
    }
    // As duas listas andam juntas: a última é a da frente, e é ela que recebe o que se solta.
    const auto group = spec_.floating.begin() + (found - floats_.begin());
    (*found)->raise();
    std::rotate(found, found + 1, floats_.end());
    std::rotate(group, group + 1, spec_.floating.end());
}

} // namespace Draw::Zones
