#include "color_palette_widget.hpp"

#include "../../io/user_settings_palette_io.hpp"
#include <QColor>
#include <QEvent>
#include <QFileDialog>
#include <QGridLayout>
#include <QImage>
#include <QLabel>
#include <QLayoutItem>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kSwatchSize = 20;
constexpr int kSwatchSpacing = 2;
constexpr int kPanelMargin = 6;

QString SwatchStyle(Color32 c) {
    return QStringLiteral("QToolButton { background-color: rgb(%1,%2,%3); border: 1px solid #777; }")
        .arg(c.r).arg(c.g).arg(c.b);
}

// deleteLater: a amostra clicada é apagada durante o próprio `clicked` (clicar repõe as recentes).
void ClearGrid(QGridLayout* grid) {
    while (QLayoutItem* item = grid->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

} // namespace

ColorPaletteWidget::ColorPaletteWidget(UserSettingsStore& store, QWidget* parent)
    : QWidget(parent), store_(store) {
    BuildUi();
    connect(&store_, &UserSettingsStore::paletteChanged, this, &ColorPaletteWidget::Refresh);
    Refresh();
}

void ColorPaletteWidget::BuildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    scroll_ = new QScrollArea(this);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->viewport()->installEventFilter(this);   // largura nova = outra conta de colunas
    outer->addWidget(scroll_);
    auto* content = new QWidget(scroll_);
    scroll_->setWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(kPanelMargin, kPanelMargin, kPanelMargin, kPanelMargin);
    layout->setSpacing(kPanelMargin);

    auto* extract = new QPushButton(QStringLiteral("Extrair paleta da imagem..."), this);
    extract->setToolTip(QStringLiteral("Ler as cores dominantes de um arquivo de imagem"));
    connect(extract, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Imagem para extrair a paleta"), {},
            QStringLiteral("Imagens (*.png *.jpg *.jpeg *.bmp *.ppm);;Todos os arquivos (*)"));
        if (path.isEmpty()) {
            return;
        }
        const QImage loaded(path);
        if (loaded.isNull()) {
            return;
        }
        const QImage rgba = loaded.convertToFormat(QImage::Format_RGBA8888);
        const auto palette = ExtractPalette(
            reinterpret_cast<const uint8_t*>(rgba.constBits()),
            static_cast<size_t>(rgba.sizeInBytes()) / 4u, kDefaultPaletteMaxColors);
        store_.SetImagePalette(palette);
    });

    recent_grid_ = new QGridLayout();
    recent_grid_->setSpacing(kSwatchSpacing);
    recent_grid_->setAlignment(Qt::AlignLeft);
    layout->addLayout(recent_grid_);
    layout->addWidget(new QLabel(QStringLiteral("Paleta da imagem"), this));
    palette_grid_ = new QGridLayout();
    palette_grid_->setSpacing(kSwatchSpacing);
    palette_grid_->setAlignment(Qt::AlignLeft);
    layout->addLayout(palette_grid_);
    layout->addWidget(extract);
    layout->addStretch(1);
}

void ColorPaletteWidget::FillGrid(QGridLayout* grid, const std::vector<Color32>& colors) {
    ClearGrid(grid);
    for (size_t i = 0; i < colors.size(); ++i) {
        const Color32 c = colors[i];
        auto* swatch = new QToolButton(this);
        swatch->setFixedSize(kSwatchSize, kSwatchSize);
        swatch->setStyleSheet(SwatchStyle(c));
        swatch->setToolTip(QStringLiteral("R%1 G%2 B%3").arg(c.r).arg(c.g).arg(c.b));
        connect(swatch, &QToolButton::clicked, this, [this, c]() { emit colorPicked(c); });
        grid->addWidget(swatch, static_cast<int>(i) / columns_, static_cast<int>(i) % columns_);
    }
}

int ColorPaletteWidget::ColumnsThatFit() const {
    const int width = scroll_->viewport()->width() - 2 * kPanelMargin + kSwatchSpacing;
    return std::max(1, width / (kSwatchSize + kSwatchSpacing));
}

bool ColorPaletteWidget::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Resize && watched == scroll_->viewport() && ColumnsThatFit() != columns_) {
        Refresh();
    }
    return QWidget::eventFilter(watched, event);
}

void ColorPaletteWidget::Refresh() {
    columns_ = ColumnsThatFit();
    FillGrid(recent_grid_, store_.Settings().palette.recent_colors);
    FillGrid(palette_grid_, store_.Settings().palette.image_palette);
}

} // namespace Draw
