// As peças que só existem nas interfaces por zonas: o banco as faz na primeira vez que alguém pede.
#include "piece_bank.hpp"

#include "../canvas/canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../main_window/startmain.h"
#include "../tool_panels/tool_panel_widget.hpp"
#include "brush_chip.hpp"
#include "brush_strip.hpp"
#include "piece_icons.hpp"
#include "small_pieces.hpp"
#include "stabilizer_piece.hpp"
#include "stroke_aids.hpp"
#include "tool_options.hpp"
#include <QAction>
#include <QMenuBar>

namespace Draw::Zones {

QWidget* PieceBank::MakeOwnPiece(const QString& id) {
    QWidget* piece = MakeProgramPiece(id);
    if (!piece) {
        piece = MakeStrokePiece(id);
    }
    return piece ? piece : MakeToolPiece(id);
}

QWidget* PieceBank::MakeProgramPiece(const QString& id) {
    if (id == "menub") {
        return MakeMenuButton(*menu_bar_, parking_);
    }
    if (id == "novo") {
        QToolButton* button = new PieceButton(id, QString(), UiText::tr("Novo desenho"), parking_);
        connect(button, &QToolButton::clicked, &window_, &StartMain::OnNewFile);
        return button;
    }
    if (id == "tema") {
        QToolButton* button = new PieceButton(id, QString(), UiText::tr("Trocar entre tema claro e escuro"), parking_);
        connect(button, &QToolButton::clicked, this, [this, button]() { emit themeSwitchRequested(button); });
        return button;
    }
    if (id == "desf") {
        return MakeUndoRedo(*window_.GetCanvasWidget(), parking_);
    }
    if (id == "interface") {
        QToolButton* button = new PieceButton(id, UiText::tr("Interface"), UiText::tr("Trocar de interface"), parking_);
        connect(button, &QToolButton::clicked, this, [this, button]() { emit interfacePickRequested(button); });
        return button;
    }
    if (id == "imers") {
        QToolButton* button = new PieceButton(id, QString(), UiText::tr("Recolher tudo para as bordas (Tab)"), parking_);
        connect(button, &QToolButton::clicked, this, &PieceBank::immersiveRequested);
        return button;
    }
    return nullptr;
}

QWidget* PieceBank::MakeStrokePiece(const QString& id) {
    ToolPanelWidget& panel = *window_.GetToolPanelWidget();
    CanvasWidget& canvas = *window_.GetCanvasWidget();
    if (id == "tam") {
        return MakeSliderMirror(UiText::tr("Tamanho"), *panel.SizeSlider(), *panel.SizeValue(), parking_);
    }
    if (id == "opa") {
        return MakeSliderMirror(UiText::tr("Densidade"), *panel.DensitySlider(), *panel.DensityValue(), parking_);
    }
    if (id == "suav") {
        return MakeStabilizerPiece(panel, parking_);
    }
    if (id == "press") {
        return MakePressureSwitch(canvas, parking_);
    }
    if (id == "simet") {
        return MakeSymmetrySwitch(canvas, panel, parking_);
    }
    if (id == "guia") {
        return MakeGuideSwitch(canvas, panel, parking_);
    }
    return nullptr;
}

QWidget* PieceBank::MakeToolPiece(const QString& id) {
    ToolPanelWidget& panel = *window_.GetToolPanelWidget();
    if (id == "vista") {
        std::vector<ViewSwitch> switches;
        for (const auto& [name, action] : {std::pair(UiText::tr("P&&B"), "ActionViewGrayscale"),
                                           std::pair(UiText::tr("Réguas"), "actionMostrarReguas"),
                                           std::pair(UiText::tr("Guias"), "actionMostrarGuias")}) {
            switches.push_back({name, window_.findChild<QAction*>(QLatin1String(action))});
        }
        return MakeViewControls(*window_.GetCanvasWidget(), switches, parking_);
    }
    if (id == "ferr") {
        auto* options = new ToolOptions(panel, parking_);
        connect(options, &ToolOptions::moreRequested, this, [this]() { emit panelAsked(QStringLiteral("basico")); });
        connect(options, &ToolOptions::contentsChanged, &pieces_changed_, qOverload<>(&QTimer::start));
        return options;
    }
    if (id == "pinc") {
        auto* strip = new BrushStrip(panel, parking_);
        connect(strip, &BrushStrip::brushesWanted, this, [this](QWidget* anchor) {
            static_cast<BrushChip*>(Take(QStringLiteral("atual")))->OpenPicker(*anchor);
        });
        return strip;
    }
    if (id == "atual") {
        auto* chip = new BrushChip(panel, parking_);
        connect(chip, &BrushChip::advancedRequested, this, [this]() { emit panelAsked(QStringLiteral("basico")); });
        return chip;
    }
    if (id == "tools") {
        auto* grid = new ToolGrid(panel, parking_);
        grid->AddColorChip(*window_.GetColorWheelWidget());
        return grid;
    }
    return nullptr;
}

} // namespace Draw::Zones
