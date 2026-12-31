#include "creator_structure_page.hpp"
#include "ui_creator_structure_page.h"
#include "ui_creator_zone_row.h"

#include "../common/ui_text.hpp"
#include "creator_controls.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_file.hpp"
#include "../interface/interface_thumbnail.hpp"
#include "../interface/theme_shades.hpp"
#include <QSignalBlocker>
#include <QToolButton>
#include <algorithm>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {

constexpr QSize kThumbnail(126, 72);
constexpr int kGalleryColumns = 2;
constexpr int kZoneRowPx = 38;

QString Counted(int count) {
    return count == 1 ? UiText::tr("1 peça") : UiText::tr("%1 peças").arg(count);
}

QString ZoneSummary(const ZoneSpec& zone) {
    if (!zone.on) {
        return UiText::tr("Desligada");
    }
    const auto spacers = std::count_if(zone.pieces.begin(), zone.pieces.end(), &IsSpacer);
    return ModeName(zone.mode) + QStringLiteral(" · ") + Counted(static_cast<int>(zone.pieces.size() - spacers));
}

} // namespace

StructurePage::StructurePage(Model& model, QWidget* parent)
    : QWidget(parent), model_(model), ui_(std::make_unique<Ui::CreatorStructurePage>()) {
    ui_->setupUi(this);
    for (const ZoneId id : kAllZones) {
        AddZone(id);
    }
    RefreshGallery();
}

StructurePage::~StructurePage() = default;

void StructurePage::AddZone(ZoneId id) {
    auto* row = new QPushButton(this);
    Ui::CreatorZoneRow line;
    line.setupUi(row);
    row->setFixedHeight(kZoneRowPx);
    row->setAccessibleName(ZoneName(id));
    line.name->setText(ZoneName(id));
    line.on->setAccessibleName(UiText::tr("Ligar %1").arg(ZoneName(id)));
    const auto show = [this, id, row, on = line.on, info = line.info]() {
        const ZoneSpec& zone = model_.Spec().At(id);
        const QSignalBlocker quiet(on);
        on->setChecked(zone.on);
        on->update();
        row->setChecked(model_.Zone() == id);
        info->setText(ZoneSummary(zone));
    };
    connect(line.on, &QAbstractButton::toggled, this, [this, id](bool checked) {
        model_.Edit([&](InterfaceSpec& s) { s.At(id).on = checked; });
        model_.SelectZone(id);
    });
    connect(row, &QPushButton::clicked, this, [this, id, show]() {
        model_.SelectZone(id);
        show();   // clicar na que já está escolhida não pode desmarcá-la
    });
    connect(&model_, &Model::changed, row, show);
    connect(&model_, &Model::selectionChanged, row, show);
    show();
    ui_->zones->addWidget(row);
}

void StructurePage::RefreshGallery() {
    while (QLayoutItem* item = ui_->gallery->takeAt(0)) {
        if (item->widget()) {
            item->widget()->hide();
            item->widget()->deleteLater();
        }
        delete item;
    }
    std::vector<InterfaceSpec> all = FactoryInterfaces();
    for (InterfaceSpec& saved : LoadSaved()) {
        all.push_back(std::move(saved));
    }
    int index = 0;
    for (const InterfaceSpec& spec : all) {
        ui_->gallery->addWidget(MakeGalleryCard(spec), index / kGalleryColumns, index % kGalleryColumns);
        ++index;
    }
}

QWidget* StructurePage::MakeGalleryCard(const InterfaceSpec& spec) {
    static const QPixmap art(QStringLiteral(":/creator/sample.png"));
    const QPixmap picture = InterfaceThumbnail(spec, BuildTheme(spec.theme), kThumbnail, art);
    QToolButton* button = MakeCard(ShownName(spec), QIcon(picture), kThumbnail, this);
    button->setObjectName(QStringLiteral("galleryItem"));
    const auto show = [this, button, name = spec.name]() {
        button->setChecked(model_.Spec().name == name || model_.Spec().based_on == name);
    };
    connect(&model_, &Model::changed, button, show);
    show();
    button->setToolTip(spec.IsFactory() ? UiText::tr("De fábrica. Ao mexer, vira uma cópia sua.")
                                        : UiText::tr("Sua. Botão direito apaga."));
    connect(button, &QToolButton::clicked, this, [this, spec, show]() {
        model_.Open(spec);
        show();   // clicar na que já está aberta não pode desmarcá-la
    });
    if (!spec.IsFactory()) {
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QWidget::customContextMenuRequested, this, [this, name = spec.name]() {
            emit deleteRequested(name);
        });
    }
    return button;
}

} // namespace Draw::Creator
