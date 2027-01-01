// O tamanho que a zona pede e o que fazer quando não cabe.
#include "zone_frame.hpp"

#include "../common/ui_text.hpp"
#include "brush_strip.hpp"
#include "drag_strip.hpp"
#include "piece_bank.hpp"
#include "small_pieces.hpp"
#include <QBoxLayout>
#include <QMenuBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr int kMinSpacerPx = 12;
constexpr int kMinBarTabsPx = 240;
constexpr int kBarLinePx = 1;   // a linha do lado do desenho sai da altura das peças

// Peças que nunca vão para o "»": sem elas não há como chegar ao resto do programa.
bool AlwaysShown(const QString& id) {
    return id == "menu" || id == "menub";
}

// A ordem de sair para o "»": primeiro o que se usa de vez em quando, por último o desfazer.
enum class Leaves { First, Middle, Last };

Leaves WhenLeaves(const QString& id) {
    if (id == "tema" || id == "interface" || id == "imers") {
        return Leaves::First;
    }
    return id == "desf" ? Leaves::Last : Leaves::Middle;
}

// Mais baixa do que pede, a barra de menus do Qt esconde todos os nomes.
int LeastHeightOf(const QWidget& widget) {
    const int least = std::max(widget.minimumSizeHint().height(), widget.minimumHeight());
    return qobject_cast<const QMenuBar*>(&widget) ? std::max(least, widget.sizeHint().height() + kBarLinePx) : least;
}

int BarWidthOf(const QString& id, const QWidget& widget) {
    if (IsSpacer(id)) {
        return kMinSpacerPx;
    }
    if (id == "abas" || id == "status" || id == "rapida") {
        return std::max(kMinBarTabsPx, widget.minimumWidth());   // encolhem e rolam sozinhas
    }
    if (id == "pinc") {
        return 0;   // fica com a sobra: nunca manda outra peça para o "»"
    }
    return std::max(widget.sizeHint().width(), widget.minimumWidth());
}

} // namespace

bool IsElastic(const QString& id) {
    const PieceInfo* info = FindPiece(id);
    return (info && info->shape == PieceShape::Panel) || id == "abas" || id == "status" ||
           id == "rapida" || id == "pinc";
}

bool ZoneFrame::TabsHugContents() const {
    return zone_.pieces.contains(QStringLiteral("pinc")) || zone_.pieces.contains(QStringLiteral("novo"));
}

int ZoneFrame::RoomFor(const ShownPiece& piece) const {
    const int width = BarWidthOf(piece.id, *piece.widget);
    // Poucos desenhos abertos: o que as abas não usam é das outras peças.
    return piece.id == "abas" && TabsHugContents() ? std::min(width, piece.widget->sizeHint().width()) : width;
}

int ZoneFrame::Thickness() const {
    const int margins = overlay_ ? 2 * kOverlayMarginPx : 0;
    if (IsHorizontal(id_)) {
        int needed = 0;
        for (const ShownPiece& piece : shown_) {
            if (piece.widget && !IsSpacer(piece.id)) {
                needed = std::max(needed, LeastHeightOf(*piece.widget));
            }
        }
        return std::max(zone_.size, needed + margins);
    }
    int needed = 0;
    for (const ShownPiece& piece : shown_) {
        if (piece.widget) {
            needed = std::max(needed, piece.widget->minimumSizeHint().width());
        }
    }
    if (MissingHeight() > 0) {
        needed += scroll_->verticalScrollBar()->sizeHint().width();   // a barra de rolar não come as peças
    }
    return std::clamp(needed + 2 * kColumnMarginPx + margins, zone_.size, std::max(zone_.size, kMaxColumnPx));
}

int ZoneFrame::ColumnHeight() const {
    int total = 2 * kColumnMarginPx + PinLength();
    const int inner = std::max(1, width() - 2 * kColumnMarginPx - (overlay_ ? 2 * kOverlayMarginPx : 0));
    for (const ShownPiece& piece : shown_) {
        if (!piece.widget || piece.tabbed || !bank_.IsInUse(piece.id)) {
            continue;
        }
        const auto* grid = qobject_cast<const ToolGrid*>(piece.widget.data());
        const int wanted = grid ? grid->HeightFor(inner)
                                : std::max(piece.widget->minimumSizeHint().height(), piece.widget->minimumHeight());
        const bool panel = IsPanel(piece.id) && !piece.as_button;
        total += wanted + layout_->spacing() + (panel ? kDragStripPx + layout_->spacing() : 0);
    }
    return total;
}

int ZoneFrame::WantedLength() const {
    const int margins = overlay_ ? 2 * kOverlayMarginPx : 0;
    if (!IsHorizontal(id_)) {
        return ColumnHeight() + margins;
    }
    int total = 2 * kBarSideMarginPx + margins + PinLength();
    for (const ShownPiece& piece : shown_) {
        if (piece.widget && bank_.IsInUse(piece.id)) {
            total += RoomFor(piece) + kGapPx;
        }
    }
    return total;
}

int ZoneFrame::LooseLength(int room) {
    if (Stretches()) {
        return room;
    }
    const QList<QToolButton*> named = findChildren<QToolButton*>(QString::fromLatin1(kNamedButton));
    for (QToolButton* button : named) {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    if (WantedLength() > room) {
        for (QToolButton* button : named) {
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        }
    }
    const int wanted = WantedLength();
    const bool alone = shown_.size() == 1;
    // Nem assim: a única peça vai para o "»", e uma faixa vazia só cobriria o desenho.
    return wanted > room && alone ? kMoreButtonWidthPx + 2 * (kBarSideMarginPx + kOverlayMarginPx)
                                  : std::min(room, wanted + FavoritesLength());
}

int ZoneFrame::FavoritesLength() const {
    for (const ShownPiece& piece : shown_) {
        if (const auto* favorites = qobject_cast<const BrushStrip*>(piece.widget.data()); favorites && bank_.IsInUse(piece.id)) {
            return favorites->ComfortableWidth();
        }
    }
    return 0;
}

bool ZoneFrame::HasElasticPiece() const {
    return std::any_of(shown_.begin(), shown_.end(), [](const ShownPiece& piece) {
        return !piece.as_button && IsElastic(piece.id);
    });
}

bool ZoneFrame::Stretches() const {
    return std::any_of(shown_.begin(), shown_.end(), [](const ShownPiece& piece) {
        return IsSpacer(piece.id) || piece.id == "status" || piece.id == "rapida";
    });
}

bool ZoneFrame::HoldsPanels() const {
    return std::any_of(shown_.begin(), shown_.end(), [](const ShownPiece& piece) {
        return !piece.as_button && IsPanel(piece.id);
    });
}

int ZoneFrame::LooseHeight(int room) const {
    if (!HoldsPanels()) {
        return std::min(room, WantedLength());
    }
    // Sem escolha, tudo o que há: no mínimo de cada painel não dá para usar nenhum.
    return zone_.height > 0 ? std::min(room, zone_.height) : room;
}

void ZoneFrame::HideIdlePieces() {
    for (ShownPiece& piece : shown_) {
        const bool idle = !bank_.IsInUse(piece.id);
        if (piece.widget && (idle || piece.idle)) {
            piece.widget->setVisible(!idle);
        }
        piece.idle = idle;
    }
}

void ZoneFrame::FitContents() {
    HideIdlePieces();
    if (IsHorizontal(id_)) {
        FitBar();
    } else {
        FitColumn();
    }
}

void ZoneFrame::FitBar() {
    int missing = WantedLength() - width();
    for (const ShownPiece& piece : shown_) {
        if (auto* favorites = qobject_cast<BrushStrip*>(piece.widget.data())) {
            favorites->SetRoom(std::max(0, -missing));
        }
    }
    if (missing > 0) {
        missing += kMoreButtonWidthPx + kGapPx;
    }
    for (ShownPiece& piece : shown_) {
        piece.shown = !piece.idle;
    }
    for (const Leaves turn : {Leaves::First, Leaves::Middle, Leaves::Last}) {
        for (auto it = shown_.rbegin(); it != shown_.rend() && missing > 0; ++it) {
            const bool stays = it->idle || IsSpacer(it->id) || AlwaysShown(it->id) || !it->widget;
            if (stays || WhenLeaves(it->id) != turn) {
                continue;
            }
            it->shown = false;
            missing -= RoomFor(*it) + kGapPx;
        }
    }
    for (const ShownPiece& piece : shown_) {
        if (piece.widget) {
            piece.widget->setVisible(piece.shown);
        }
    }
    QStringList names;
    for (const QString& id : OverflowPieces()) {
        names << UiText::tr(FindPiece(id)->name);
    }
    more_->setVisible(!names.isEmpty());
    more_->setToolTip(UiText::tr("Não couberam: %1").arg(names.join(QStringLiteral(", "))));
}

void ZoneFrame::FitColumn() {
    names_dropped_ = false;
    ToolGrid* grid = nullptr;
    for (const ShownPiece& piece : shown_) {
        if (auto* found = qobject_cast<ToolGrid*>(piece.widget.data())) {
            grid = found;
        }
    }
    if (!grid) {
        return;
    }
    grid->SetNames(tool_names_);
    // Faltando altura, a bolinha da cor sai antes dos nomes; sem os nomes, ela pode caber de novo.
    grid->ShowColorChip(true);
    grid->ShowColorChip(MissingHeight() == 0);
    if (tool_names_ && MissingHeight() > 0) {
        grid->SetNames(false);
        names_dropped_ = true;
        grid->ShowColorChip(true);
        grid->ShowColorChip(MissingHeight() == 0);
    }
    const int margins = 2 * kColumnMarginPx + (overlay_ ? 2 * kOverlayMarginPx : 0);
    grid->setFixedHeight(grid->HeightFor(std::max(1, width() - margins)));
}

QStringList ZoneFrame::OverflowPieces() const {
    QStringList ids;
    for (const ShownPiece& piece : shown_) {
        if (!piece.shown && !piece.idle) {
            ids << piece.id;
        }
    }
    return ids;
}

int ZoneFrame::MissingHeight() const {
    return IsHorizontal(id_) ? 0 : std::max(0, WantedLength() - height());
}

} // namespace Draw::Zones
