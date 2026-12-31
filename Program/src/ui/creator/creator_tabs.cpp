#include "creator_tabs.hpp"
#include "ui_creator_behaviour_page.h"
#include "ui_creator_measures_page.h"
#include "ui_creator_pieces_page.h"

#include "../common/ui_text.hpp"
#include "creator_color_page.hpp"
#include "creator_controls.hpp"
#include "creator_look.hpp"
#include "creator_structure_page.hpp"
#include "piece_list.hpp"
#include <QScrollArea>
#include <QStackedWidget>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {

constexpr Range kRadius{0, 200, "%"};
constexpr Range kFont{80, 150, "%"};
constexpr Range kEdge{kMinEdgePx, kMaxEdgePx, " px"};
constexpr int kPickerMarginPx = 14;

} // namespace

CreatorTabs::CreatorTabs(Model& model, QWidget* parent) : QWidget(parent), model_(model) {
    setObjectName(QStringLiteral("creatorTabs"));
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 12, 0, 0);
    column->setSpacing(4);
    picker_ = new Segmented({UiText::tr("Estrutura"), UiText::tr("Peças"), UiText::tr("Ação"),
                             UiText::tr("Cor"), UiText::tr("Medidas")}, this);
    auto* top = new QHBoxLayout();
    top->setContentsMargins(kPickerMarginPx, 0, kPickerMarginPx, 0);
    top->addWidget(picker_);
    column->addLayout(top);
    pages_ = new QStackedWidget(this);
    column->addWidget(pages_, 1);

    structure_ = new StructurePage(model_, this);
    connect(structure_, &StructurePage::deleteRequested, this, &CreatorTabs::deleteRequested);
    AddPage(structure_);
    AddPage(MakePieces());
    AddPage(MakeBehaviour());
    AddPage(new ColorPage(model_, this));
    AddPage(MakeMeasures());
    connect(picker_, &Segmented::picked, pages_, &QStackedWidget::setCurrentIndex);
    picker_->SetCurrent(0);
}

void CreatorTabs::RefreshGallery() {
    structure_->RefreshGallery();
}

void CreatorTabs::setCurrentIndex(int index) {
    picker_->Pick(index);
}

int CreatorTabs::count() const {
    return pages_->count();
}

void CreatorTabs::AddPage(QWidget* page) {
    auto* scroll = new QScrollArea(pages_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    pages_->addWidget(scroll);
}

QWidget* CreatorTabs::MakePieces() {
    auto* page = new QWidget(this);
    Ui::CreatorPiecesPage ui;
    ui.setupUi(page);
    auto* list = new PieceList(model_, page);
    connect(ui.search, &QLineEdit::textChanged, list, &PieceList::Filter);
    ui.page->addWidget(list, 1);
    return page;
}

QWidget* CreatorTabs::MakeBehaviour() {
    auto* page = new QWidget(this);
    Ui::CreatorBehaviourPage ui;
    ui.setupUi(page);
    for (const ZoneId id : kAllZones) {
        auto* box = new QWidget(page);
        auto* lines = new QVBoxLayout(box);
        lines->setContentsMargins(0, 2, 0, 4);
        lines->setSpacing(4);
        lines->addWidget(new QLabel(ZoneName(id), box));
        lines->addWidget(MakeModePicker(model_, id, box));
        const auto show = [this, id, box]() { box->setVisible(model_.Spec().At(id).on); };
        connect(&model_, &Model::changed, box, show);
        ui.modes->addWidget(box);
        show();
    }
    BindSwitch(model_, *ui.hideWhilePainting, &InterfaceSpec::hide_while_painting);
    BindSwitch(model_, *ui.toolNames, &InterfaceSpec::tool_names);
    ui.edge->addWidget(MakeValueRow(model_, UiText::tr("Distância que abre a borda"), kEdge,
        [](const InterfaceSpec& s) { return s.edge_px; }, [](InterfaceSpec& s, int v) { s.edge_px = v; }, page));
    return page;
}

QWidget* CreatorTabs::MakeMeasures() {
    auto* page = new QWidget(this);
    Ui::CreatorMeasuresPage ui;
    ui.setupUi(page);
    for (const ZoneId id : kAllZones) {
        const Range range = IsHorizontal(id) ? Range{kMinBarPx, kMaxBarPx, " px"}
                                             : Range{kMinColumnPx, kMaxColumnPx, " px"};
        QWidget* row = MakeValueRow(model_, ZoneName(id), range,
            [id](const InterfaceSpec& s) { return s.At(id).size; },
            [id](InterfaceSpec& s, int v) { s.At(id).size = v; }, page);
        const auto show = [this, id, row]() { row->setVisible(model_.Spec().At(id).on); };
        connect(&model_, &Model::changed, row, show);
        ui.sizes->addWidget(row);
        show();
    }
    ui.looks->addWidget(MakeValueRow(model_, UiText::tr("Cantos"), kRadius,
        [](const InterfaceSpec& s) { return s.theme.radius_percent; },
        [](InterfaceSpec& s, int v) { s.theme.radius_percent = v; }, page));
    ui.looks->addWidget(MakeValueRow(model_, UiText::tr("Letras"), kFont,
        [](const InterfaceSpec& s) { return s.theme.font_percent; },
        [](InterfaceSpec& s, int v) { s.theme.font_percent = v; }, page));
    return page;
}

} // namespace Draw::Creator
