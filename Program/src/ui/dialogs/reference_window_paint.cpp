// O quadro na tela: desenhado uma vez e guardado, com os puxadores por cima.
#include "reference_window.h"
#include "reference_note_editor.hpp"
#include "ui_reference_window.h"

#include "../common/ui_text.hpp"
#include "../theme/theme.hpp"
#include <QPainter>

using Draw::ReferenceBoard;

namespace {

constexpr int kEmptyMarginPx = 24;

} // namespace

void reference_window::PaintBoard(QPainter &painter)
{
    const QSize pixels = ui->imageView->size() * ui->imageView->devicePixelRatio();
    if (shown_.size() != pixels) {
        shown_ = RenderBoard();
    }
    painter.drawPixmap(0, 0, shown_);
    if (const auto grips = Grips(); grips && !pick_mode_ && mode_ != Mode::Scribble) {
        grips->Paint(painter);
        if (!crop_.isNull()) {
            Draw::PaintReferenceCrop(painter, InView(board_.At(static_cast<size_t>(selected_))), crop_);
        }
    }
}

QPixmap reference_window::RenderBoard() const
{
    const double ratio = ui->imageView->devicePixelRatio();
    QPixmap pixels(ui->imageView->size() * ratio);
    pixels.setDevicePixelRatio(ratio);
    pixels.fill(QColor(Draw::Theme::Active().colors.surface.deep));
    QPainter painter(&pixels);
    if (board_.Empty()) {
        painter.setFont(ui->imageView->font());
        painter.setPen(QColor(Draw::Theme::Active().colors.text.secondary));
        const QRect area = ui->imageView->rect().adjusted(kEmptyMarginPx, 0, -kEmptyMarginPx, -ui->toolBar->height());
        painter.drawText(area, Qt::AlignCenter | Qt::TextWordWrap,
                         Draw::UiText::tr("Arraste imagens para cá ou cole com Ctrl+V.\n\n"
                                          "Roda do mouse: aproximar. Dois cliques numa imagem: ver de perto. "
                                          "Alt+clique: pegar a cor."));
        return pixels;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const auto to_board = [this](QPainter &into) {
        into.translate(ViewCenter() + pan_);
        into.rotate(rotation_deg_);
        into.scale(zoom_, zoom_);
    };
    Draw::PaintToned(painter, ui->imageView->rect(), tones_, [&](QPainter &into) {
        into.save();
        to_board(into);
        for (size_t i = 0; i < board_.Count(); ++i) {
            Draw::ReferenceItem item = board_.At(i);
            if (note_editor_ && static_cast<int>(i) == selected_) {
                item.note.clear();   // o texto está no editor, por cima da folha
            }
            Draw::PaintReference(into, item);
        }
        into.restore();
    });
    to_board(painter);
    painter.setBrush(Qt::NoBrush);
    for (const ReferenceBoard::Scribble &scribble : board_.Scribbles()) {
        painter.setPen(QPen(scribble.color, scribble.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(scribble.points);
    }
    return pixels;
}

void reference_window::RepaintBoard()
{
    shown_ = QPixmap();
    if (note_editor_ && selected_ >= 0) {
        note_editor_->Follow(InView(board_.At(static_cast<size_t>(selected_))));
    }
    RefreshItemBar();
    ui->imageView->update();
}
