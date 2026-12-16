// F21b/F21c/F21d — editor de pincel: abrir não muda nada, controles do catálogo escrevem no preset,
// visibilidade por modo e busca, área de teste com os mesmos pixels do motor, desenho de ponta e
// textura (simetria, emenda da textura) e gravação das máscaras em PNG.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/ui/brush/brush_editor_dialog.hpp"
#include "../src/ui/brush/brush_mask_editor.hpp"
#include "../src/ui/brush/brush_mask_panel.hpp"
#include "../src/ui/brush/brush_param_form.hpp"
#include "../src/ui/brush/brush_preview_canvas.hpp"
#include "../src/ui/brush/brush_texture_qt.hpp"
#include "../src/ui/qt_bridge/brush_tip_qt_adapter.hpp"
#include "../src/ui/brush/brush_texture_recipe_form.hpp"
#include "../src/ui/brush/brush_tip_recipe_form.hpp"
#include "../src/ui/brush/brush_stroke_thumbnail.hpp"
#include "../src/ui/brush/brush_curve_editor.hpp"
#include "../src/ui/brush/brush_sensors_form.hpp"
#include "../src/ui/brush/brush_selection_source.hpp"
#include "../src/ui/brush/brush_import.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/core/canvas/canvas.hpp"
#include <QGroupBox>
#include <QListWidget>
#include <QMouseEvent>
#include <QEventLoop>
#include <QTimer>
#include "../src/brush/brush_tip_generators.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

BrushPreset OilPreset() {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& p : presets) {
        if (p.id == "builtin_oil_pigment") {
            return p;
        }
    }
    assert(false);
    return {};
}

bool SameParams(const BrushParams& a, const BrushParams& b) {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if (desc.get(a) != desc.get(b)) {
            std::cerr << "diferente: " << desc.id << "\n";
            return false;
        }
    }
    return a.custom_tip == b.custom_tip && a.texture == b.texture;
}

uint64_t Hash(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ull;
    const SparseGrid& grid = canvas.GetLayer(0)->Grid();
    for (int y = 0; y < canvas.Height(); ++y) {
        for (int x = 0; x < canvas.Width(); ++x) {
            const Color32 c = grid.GetPixel(x, y);
            h = (h ^ ((uint32_t(c.r) << 24) | (uint32_t(c.g) << 16) | (uint32_t(c.b) << 8) | c.a)) * 1099511628211ull;
        }
    }
    return h;
}

std::vector<StrokePoint> Wave() {
    std::vector<StrokePoint> pts;
    for (int i = 0; i <= 80; ++i) {
        pts.emplace_back(Vec2(60 + i * 6.0, 180 + 60 * std::sin(i * 0.12)), 0.5 + 0.5 * std::sin(i * 0.07), 0, 0,
                         1000 + i * 8.0);
    }
    return pts;
}

void TestOpenChangesNothing() {
    std::cout << "[1] abrir e salvar sem mexer: pincel igual\n";
    const BrushPreset oil = OilPreset();
    BrushEditorDialog dlg(oil);
    assert(SameParams(dlg.GetPreset().params, oil.params));
    assert(dlg.GetPreset().name == oil.name && dlg.GetPreset().tip_image_path == oil.tip_image_path);
}

void TestControlsAndRestore() {
    std::cout << "[2] controle escreve no preset; Restaurar volta\n";
    const BrushPreset oil = OilPreset();
    BrushEditorDialog dlg(oil);
    auto* size = qobject_cast<QDoubleSpinBox*>(dlg.Form()->ControlFor(BrushParamId::Size));
    assert(size);
    size->setValue(77);
    assert(dlg.GetPreset().params.size == 77);
    auto* density = qobject_cast<QDoubleSpinBox*>(dlg.Form()->ControlFor(BrushParamId::Density));
    density->setValue(40);   // mostrado em %
    assert(std::abs(dlg.GetPreset().params.density - 0.4) < 1e-12);
    auto* follow = qobject_cast<QCheckBox*>(dlg.Form()->ControlFor(BrushParamId::FollowDirection));
    follow->setChecked(!oil.params.follow_direction);
    assert(dlg.GetPreset().params.follow_direction != oil.params.follow_direction);
    dlg.findChild<QPushButton*>("btnRestore")->click();
    assert(SameParams(dlg.GetPreset().params, oil.params));
}

void TestVisibility() {
    std::cout << "[3] so os parametros do modo; busca filtra\n";
    BrushPreset smudge = OilPreset();   // modo dedo
    BrushEditorDialog dlg(smudge);
    BrushParamForm* form = dlg.Form();
    assert(form->IsRowVisible(BrushParamId::SmudgePaint) && form->IsRowVisible(BrushParamId::Persistence));
    assert(!form->IsRowVisible(BrushParamId::Blend) && !form->IsRowVisible(BrushParamId::Dilution));
    BrushPreset pen;
    pen.params.mode = BrushPaintMode::Color;
    form->SetParams(pen.params);
    assert(!form->IsRowVisible(BrushParamId::SmudgePaint) && !form->IsRowVisible(BrushParamId::Persistence));
    assert(form->IsRowVisible(BrushParamId::MixMode) && form->IsRowVisible(BrushParamId::Size));
    dlg.findChild<QLineEdit*>("editSearch")->setText("textura");
    assert(form->IsRowVisible(BrushParamId::TextureStrength) && !form->IsRowVisible(BrushParamId::Size));
    assert(form->ControlFor(BrushParamId::Stabilizer) == nullptr);   // não é do pincel salvo
}

void TestPreviewMatchesEngine() {
    std::cout << "[4] area de teste = mesmos pixels do motor (F21b)\n";
    const BrushPreset oil = OilPreset();
    BrushEditorDialog dlg(oil);
    auto* preview = dlg.findChild<BrushPreviewCanvas*>("preview");
    preview->SetBackground(BrushPreviewCanvas::Background::Transparent);
    preview->DrawStroke(Wave());

    Canvas reference(BrushPreviewCanvas::kCanvasWidth, BrushPreviewCanvas::kCanvasHeight, 300);
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(20, 20, 20, 255));
    engine.SetParams(oil.params);
    const std::vector<StrokePoint> pts = Wave();
    engine.BeginStroke(reference, pts.front());
    for (size_t i = 1; i < pts.size(); ++i) {
        engine.UpdateStroke(reference, pts[i]);
    }
    engine.EndStroke(reference);
    assert(Hash(reference) == Hash(preview->GetCanvas()));
    assert(Hash(reference) != Hash(Canvas(BrushPreviewCanvas::kCanvasWidth, BrushPreviewCanvas::kCanvasHeight, 300)));

    // Repetir o último traço com o mesmo pincel dá o mesmo resultado.
    preview->RepeatLastStroke();
    assert(Hash(reference) == Hash(preview->GetCanvas()));
}

void TestMasks() {
    std::cout << "[5] ponta e textura desenhadas; simetria; emenda; PNG ida e volta\n";
    BrushEditorDialog dlg(OilPreset());
    auto* tip = dlg.findChild<BrushMaskPanel*>("tipPanel");
    auto* texture = dlg.findChild<BrushMaskPanel*>("texturePanel");

    // Ponta nova 64×64, traço com simetria.
    tip->findChild<QPushButton*>("btnNew")->click();
    tip->findChild<QCheckBox*>("checkMirror")->setChecked(true);
    BrushMaskEditor* tip_editor = tip->Editor();
    tip_editor->PaintSegment(Vec2(20, 30), Vec2(24, 30), 1);
    const int w = tip_editor->MaskWidth();
    assert(tip_editor->Mask()[30 * w + 22] > 200);
    assert(tip_editor->Mask()[30 * w + (w - 22)] > 200);   // espelho
    assert(dlg.GetPreset().params.custom_tip && dlg.GetPreset().params.custom_tip->Mask() == tip_editor->Mask());

    // Textura nova: pincelada na borda esquerda dá a volta e aparece na direita.
    texture->findChild<QPushButton*>("btnNew")->click();
    BrushMaskEditor* tex_editor = texture->Editor();
    tex_editor->PaintSegment(Vec2(1, 50), Vec2(1, 60), 1);
    const int tw = tex_editor->MaskWidth();
    assert(tex_editor->Mask()[55 * tw + (tw - 3)] > 0);
    assert(dlg.GetPreset().params.texture && dlg.GetPreset().params.texture_strength > 0);

    // Salvar (F21i): nada de PNG; o caminho antigo some e o .drawbrush guarda as máscaras.
    dlg.ForgetMaskFiles();
    const BrushPreset saved = dlg.GetPreset();
    assert(saved.tip_image_path.empty() && saved.texture_path.empty());
    QTemporaryDir dir;
    const std::string file = dir.filePath("salvo.drawbrush").toStdString();
    BrushPreset back;
    assert(SaveBrushFile(file, saved) && LoadBrushFile(file, back));
    assert(back.params.custom_tip && back.params.custom_tip->Mask() == tip_editor->Mask());
    assert(back.params.texture && back.params.texture->Mask() == tex_editor->Mask());
    assert(QDir(dir.path()).entryList({"*.png"}, QDir::Files).isEmpty());

    // "Ponta redonda": volta a ponta padrão.
    tip->findChild<QPushButton*>("btnRemove")->click();
    assert(!dlg.GetPreset().params.custom_tip && dlg.GetPreset().tip_image_path.empty());
}

void TestFrames() {
    std::cout << "[6] quadros da ponta animada: adicionar, duplicar, remover, salvar\n";
    BrushPreset preset = OilPreset();
    const auto a = BrushTip::FromMask(8, 8, std::vector<uint8_t>(64, 255));
    const auto b = BrushTip::FromMask(8, 8, std::vector<uint8_t>(64, 100));
    preset.params.custom_tip = a;
    preset.params.tip_frames = {a, b};
    BrushEditorDialog dlg(preset);
    auto* tip = dlg.findChild<BrushMaskPanel*>("tipPanel");
    assert(tip->FrameCount() == 2);
    assert(SameParams(dlg.GetPreset().params, preset.params));   // abrir não mexe nos quadros

    tip->SelectFrame(1);
    tip->findChild<QPushButton*>("btnFrameDuplicate")->click();   // 3 quadros: a, b, b
    tip->findChild<QPushButton*>("btnFrameAdd")->click();         // 4 quadros: a, b, b, vazio
    assert(tip->FrameCount() == 4 && dlg.GetPreset().params.tip_frames.size() == 4);
    tip->Editor()->PaintSegment(Vec2(4, 4), Vec2(4, 4), 1);       // pinta o quadro novo
    assert(dlg.GetPreset().params.tip_frames[3]->Mask()[4 * 8 + 4] > 0);
    assert(dlg.GetPreset().params.tip_frames[1]->Mask() == b->Mask());   // os outros não mudam
    tip->findChild<QPushButton*>("btnFrameRemove")->click();      // tira o selecionado (o 4º)
    assert(tip->FrameCount() == 3);

    // Salvar (F21i): os quadros ficam no preset e voltam do .drawbrush, sem PNG.
    dlg.ForgetMaskFiles();
    const BrushPreset saved = dlg.GetPreset();
    assert(saved.tip_frame_paths.empty() && saved.tip_image_path.empty());
    QTemporaryDir dir;
    const std::string file = dir.filePath("quadros.drawbrush").toStdString();
    BrushPreset back;
    assert(SaveBrushFile(file, saved) && LoadBrushFile(file, back));
    assert(back.params.tip_frames.size() == 3);
    for (size_t i = 0; i < back.params.tip_frames.size(); ++i) {
        assert(back.params.tip_frames[i]->Mask() == saved.params.tip_frames[i]->Mask());
    }
    // Ordem em sequência e a fita vêm do catálogo (sem código de interface à parte).
    assert(dlg.Form()->ControlFor(BrushParamId::TipFrameOrder) != nullptr);
    assert(dlg.Form()->ControlFor(BrushParamId::Ribbon) != nullptr);
    assert(dlg.Form()->ControlFor(BrushParamId::RibbonScale) != nullptr);
}

void TestTextureRecipe() {
    std::cout << "[7] textura procedural: gerar, semente, pintar vira fixa\n";
    BrushEditorDialog dlg(OilPreset());
    auto* form = dlg.findChild<BrushTextureRecipeForm*>("textureRecipe");
    form->findChild<QComboBox*>("comboSource")->setCurrentIndex(static_cast<int>(TextureSource::Noise));
    BrushPreset p = dlg.GetPreset();
    assert(p.texture_recipe.source == TextureSource::Noise);
    const auto expected = TextureFromRecipe(p.texture_recipe);
    assert(expected && p.params.texture && p.params.texture->Mask() == expected->Mask());

    form->findChild<QSpinBox*>("spinSeed")->setValue(static_cast<int>(p.texture_recipe.seed) + 1);
    assert(dlg.GetPreset().params.texture->Mask() != expected->Mask());
    assert(dlg.GetPreset().texture_recipe.seed == p.texture_recipe.seed + 1);

    auto* panel = dlg.findChild<BrushMaskPanel*>("texturePanel");
    panel->Editor()->PaintSegment(Vec2(10, 10), Vec2(30, 10), 1);
    assert(dlg.GetPreset().texture_recipe.source == TextureSource::Baked);   // à mão: fixa

    assert(dlg.Form()->ControlFor(BrushParamId::TextureOffsetX) && dlg.Form()->ControlFor(BrushParamId::TexturePerDab));
}

void TestTipRecipe() {
    std::cout << "[8] ponta procedural: gerar, quadros, pintar vira fixa\n";
    BrushEditorDialog dlg(OilPreset());
    auto* form = dlg.findChild<BrushTipRecipeForm*>("tipRecipe");
    form->findChild<QSpinBox*>("spinDensity")->setValue(60);   // fonte ainda fixa: nada muda
    assert(dlg.GetPreset().tip_recipe.source == TipSource::Baked);
    form->findChild<QComboBox*>("comboTipSource")->setCurrentIndex(static_cast<int>(TipSource::Procedural));
    form->findChild<QSpinBox*>("spinFrames")->setValue(3);
    const BrushPreset p = dlg.GetPreset();
    assert(p.tip_recipe.source == TipSource::Procedural && p.tip_recipe.frames == 3);
    assert(p.params.tip_frames.size() == 3);
    for (int i = 0; i < 3; ++i) {
        assert(p.params.tip_frames[static_cast<size_t>(i)]->Mask() == GenerateProceduralTip(p.tip_recipe, i));
    }
    assert(p.params.custom_tip->Mask() == GenerateProceduralTip(p.tip_recipe, 0));

    auto* tip = dlg.findChild<BrushMaskPanel*>("tipPanel");
    tip->Editor()->PaintSegment(Vec2(5, 5), Vec2(9, 5), 1);
    assert(dlg.GetPreset().tip_recipe.source == TipSource::Baked);   // à mão: fixa
}

// Pixels com tinta (não branco e não transparente) na imagem.
int InkedPixels(const QImage& image) {
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            count += (c.alpha() > 0 && (c.red() < 200 || c.green() < 200 || c.blue() < 200)) ? 1 : 0;
        }
    }
    return count;
}

void TestThumbnail() {
    std::cout << "[9] miniatura: carimbo e fita, refeita apos a espera, tamanho que cabe\n";
    BrushPreset pen;
    pen.params.size = 20;
    BrushEditorDialog dlg(pen);
    auto* thumb = dlg.findChild<BrushStrokeThumbnail*>("thumbnail");
    thumb->RenderNow();
    assert(InkedPixels(thumb->DabImage()) > 50 && InkedPixels(thumb->StripImage()) > 300);
    const QImage before = thumb->StripImage();

    auto* size = qobject_cast<QDoubleSpinBox*>(dlg.Form()->ControlFor(BrushParamId::Size));
    size->setValue(4000);   // enorme: reduzido para caber
    QEventLoop loop;
    QTimer::singleShot(150, &loop, &QEventLoop::quit);
    loop.exec();   // a espera do refazer passa sozinha
    assert(thumb->StripImage() != before);
    assert(thumb->ShownSize() < 4000 && thumb->ShownSize() <= BrushStrokeThumbnail::kStripHeight);

    BrushPreset smudge = OilPreset();   // dedo: desenha sobre faixas coloridas
    BrushEditorDialog dlg2(smudge);
    auto* t2 = dlg2.findChild<BrushStrokeThumbnail*>("thumbnail");
    t2->RenderNow();
    assert(t2->StripImage().pixelColor(2, 2) != QColor(255, 255, 255));

    // Fita: o "carimbo" é um trecho reto (um ponto sozinho não desenharia nada).
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& p : presets) {
        if (p.id == "builtin_lace_ribbon") {
            BrushEditorDialog dlg3(p);
            auto* t3 = dlg3.findChild<BrushStrokeThumbnail*>("thumbnail");
            t3->RenderNow();
            assert(InkedPixels(t3->DabImage()) > 50);
        }
    }
}

void Click(QWidget* w, QEvent::Type type, Qt::MouseButton button, QPointF at) {
    const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(button);
    const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : button;   // mover: nenhum botão muda
    QMouseEvent ev(type, at, w->mapToGlobal(at), changed, held, Qt::NoModifier);
    QApplication::sendEvent(w, &ev);
}

void TestSensors() {
    std::cout << "[10] sensores: carregar, criar, alvo, curva pronta, arrastar e apagar ponto, restaurar\n";
    BrushPreset with = OilPreset();
    with.params.sensors = {SensorLink{SensorTarget::Hue, SensorInput::Direction, {{0, 0}, {1, 1}}},
                           SensorLink{SensorTarget::Size, SensorInput::Speed, {{0, 1}, {1, 0}}}};
    BrushEditorDialog dlg(with);
    auto* form = dlg.findChild<BrushSensorsForm*>("sensorsForm");
    auto* list = form->findChild<QListWidget*>("listSensors");
    assert(list->count() == 2 && dlg.GetPreset().params.sensors == with.params.sensors);
    form->findChild<QPushButton*>("btnRemoveSensor")->click();
    form->findChild<QPushButton*>("btnRemoveSensor")->click();
    assert(dlg.GetPreset().params.sensors.empty() && !form->findChild<QGroupBox*>("sensorBox")->isEnabled());

    form->findChild<QPushButton*>("btnAddSensor")->click();
    assert(dlg.GetPreset().params.sensors == std::vector<SensorLink>{SensorLink{}});
    form->findChild<QComboBox*>("comboTarget")->setCurrentIndex(static_cast<int>(SensorTarget::Opacity));
    form->findChild<QComboBox*>("comboInput")->setCurrentIndex(static_cast<int>(SensorInput::Tilt));
    assert(dlg.GetPreset().params.sensors[0].target == SensorTarget::Opacity &&
           dlg.GetPreset().params.sensors[0].input == SensorInput::Tilt);
    assert(list->item(0)->text().startsWith("Opacidade"));
    form->findChild<QPushButton*>("btnCurveInverted")->click();
    assert((dlg.GetPreset().params.sensors[0].curve == std::vector<CurvePoint>{{0, 1}, {1, 0}}));

    auto* curve = form->findChild<BrushCurveEditor*>("curveEditor");
    assert(curve->Curve() == dlg.GetPreset().params.sensors[0].curve);
    curve->resize(220, 220);
    Click(curve, QEvent::MouseButtonPress, Qt::LeftButton, curve->ToScreen({0.5, 0.2}));   // ponto novo
    Click(curve, QEvent::MouseMove, Qt::LeftButton, curve->ToScreen({0.5, 0.9}));          // arrastado
    Click(curve, QEvent::MouseButtonRelease, Qt::LeftButton, curve->ToScreen({0.5, 0.9}));
    const std::vector<CurvePoint> dragged = dlg.GetPreset().params.sensors[0].curve;
    assert(dragged.size() == 3 && std::abs(dragged[1].x - 0.5) < 0.01 && std::abs(dragged[1].y - 0.9) < 0.01);
    Click(curve, QEvent::MouseButtonPress, Qt::LeftButton, curve->ToScreen({0, 1}));       // ponta: só sobe/desce
    Click(curve, QEvent::MouseMove, Qt::LeftButton, curve->ToScreen({0.3, 0.4}));
    Click(curve, QEvent::MouseButtonRelease, Qt::LeftButton, curve->ToScreen({0.3, 0.4}));
    assert(dlg.GetPreset().params.sensors[0].curve[0].x == 0 && std::abs(dlg.GetPreset().params.sensors[0].curve[0].y - 0.4) < 0.01);
    Click(curve, QEvent::MouseButtonPress, Qt::RightButton, curve->ToScreen(dragged[1]));  // apaga o do meio
    assert(dlg.GetPreset().params.sensors[0].curve.size() == 2);
    assert(IsValidSensorList(dlg.GetPreset().params.sensors));

    dlg.findChild<QPushButton*>("btnRestore")->click();
    assert(dlg.GetPreset().params.sensors == with.params.sensors && list->count() == 2);
}

void TestSimulatedMouseInput() {
    std::cout << "[11] mouse: pressao/inclinacao simuladas chegam ao traco (F21b)\n";
    BrushPreset pen;
    pen.params.size = 24;
    pen.params.min_size_ratio = 0.2;
    pen.params.spacing = 0.1;
    BrushEditorDialog dlg(pen);
    auto* preview = dlg.Preview();
    preview->resize(BrushPreviewCanvas::kCanvasWidth, BrushPreviewCanvas::kCanvasHeight);
    preview->SetBackground(BrushPreviewCanvas::Background::Transparent);

    preview->SetSimulatedPressure(0.35);
    preview->SetSimulatedTiltDegrees(40);
    assert(std::abs(preview->SimulatedPressure() - 0.35) < 1e-12);
    assert(std::abs(preview->SimulatedTiltDegrees() - 40) < 1e-12);
    preview->SetSimulatedPressure(5);   // clampa em 100%
    preview->SetSimulatedTiltDegrees(200);
    assert(preview->SimulatedPressure() == 1.0 && preview->SimulatedTiltDegrees() == 90.0);
    preview->SetSimulatedPressure(0.35);
    preview->SetSimulatedTiltDegrees(40);

    // Widget do tamanho do canvas: a posição do mouse vira pixel 1:1.
    Click(preview, QEvent::MouseButtonPress, Qt::LeftButton, QPointF(80, 120));
    Click(preview, QEvent::MouseMove, Qt::LeftButton, QPointF(200, 120));
    Click(preview, QEvent::MouseMove, Qt::LeftButton, QPointF(320, 160));
    Click(preview, QEvent::MouseButtonRelease, Qt::LeftButton, QPointF(320, 160));

    const std::vector<StrokePoint>& stroke = preview->LastStroke();
    assert(stroke.size() >= 3);
    for (const StrokePoint& pt : stroke) {
        assert(std::abs(pt.pressure - 0.35) < 1e-9);
        assert(std::abs(pt.tilt - DegToRad(40)) < 1e-9);
    }
    const Canvas empty(BrushPreviewCanvas::kCanvasWidth, BrushPreviewCanvas::kCanvasHeight, 300);
    assert(Hash(preview->GetCanvas()) != Hash(empty));
}

void TestDuplicateAndCompare() {
    std::cout << "[12] duplicar e ver original (F21c)\n";
    const BrushPreset oil = OilPreset();
    BrushEditorDialog dlg(oil);
    auto* size = qobject_cast<QDoubleSpinBox*>(dlg.Form()->ControlFor(BrushParamId::Size));
    assert(size);
    auto* preview = dlg.Preview();
    preview->SetBackground(BrushPreviewCanvas::Background::Transparent);
    preview->DrawStroke(Wave());
    const uint64_t original_hash = Hash(preview->GetCanvas());

    // Duplicar: id novo, nome com "(Cópia)", marcado para a paleta criar em vez de sobrescrever.
    auto* duplicate = dlg.findChild<QPushButton*>("btnDuplicate");
    assert(duplicate && !dlg.Duplicated());
    duplicate->click();
    assert(dlg.Duplicated());
    assert(dlg.GetPreset().id != oil.id);
    assert(dlg.GetPreset().name.find("(Cópia)") != std::string::npos);

    // Ver original: refaz o traço com os parâmetros de quando o editor abriu.
    size->setValue(size->value() + 40);
    auto* compare = dlg.findChild<QPushButton*>("btnCompareSaved");
    assert(compare && !dlg.IsComparingSaved());
    compare->setChecked(true);
    assert(dlg.IsComparingSaved());
    assert(Hash(preview->GetCanvas()) == original_hash);

    // Comparando, mexer num controle não troca a prévia (ela continua com o original).
    size->setValue(size->value() + 40);
    assert(Hash(preview->GetCanvas()) == original_hash);

    compare->setChecked(false);
    assert(!dlg.IsComparingSaved());
    assert(Hash(preview->GetCanvas()) != original_hash);

    // Aba "Painel": desmarcar esconde no pincel; Restaurar volta a marcar.
    auto* size_check = dlg.findChild<QCheckBox*>(
        QString("panelCheck_%1").arg(static_cast<int>(BrushParamId::Size)));
    assert(size_check && size_check->isChecked());
    size_check->setChecked(false);
    const std::vector<BrushParamId> hidden = dlg.ToolPanelHidden();
    assert(std::find(hidden.begin(), hidden.end(), BrushParamId::Size) != hidden.end());
    dlg.findChild<QPushButton*>("btnRestore")->click();
    assert(size_check->isChecked() && dlg.ToolPanelHidden().empty());
}

void TestToolPanelVisibility() {
    std::cout << "[13] painel da ferramenta: esconder por pincel (F21c)\n";
    ToolPanelWidget panel;
    panel.ApplyToolPanelVisibility({BrushParamId::Size, BrushParamId::Density});
    assert(!panel.IsToolPanelRowVisible(BrushParamId::Size));
    assert(!panel.IsToolPanelRowVisible(BrushParamId::Density));
    assert(panel.IsToolPanelRowVisible(BrushParamId::Spacing));
    assert(panel.IsToolPanelRowVisible(BrushParamId::Persistence));

    panel.ApplyToolPanelVisibility({});
    assert(panel.IsToolPanelRowVisible(BrushParamId::Size));
    assert(panel.IsToolPanelRowVisible(BrushParamId::Density));
}

void TestSelectionSource() {
    std::cout << "[14] Da selecao: ponta pela cobertura e textura pela cor (F21d)\n";
    Canvas canvas(64, 64, 300);
    Layer* layer = canvas.ActiveLayer();
    for (int y = 10; y < 30; ++y) {
        for (int x = 10; x < 30; ++x) {
            layer->Grid().SetPixel(x, y, Color32(200, 40, 30, 255));
        }
    }

    // Sem seleção: a camada inteira; a cobertura segue o alfa dos pixels.
    auto whole = BrushMaskFromSelection(canvas, false);
    assert(whole && whole->Width() == 64 && whole->Height() == 64);
    assert(whole->Mask()[15 * 64 + 15] == 255);
    assert(whole->Mask()[0] == 0);

    // Com seleção: só o retângulo, sem a área transparente em volta.
    canvas.GetSelection().SelectRect(RectI(10, 10, 30, 30));
    auto tip = BrushMaskFromSelection(canvas, false);
    assert(tip && tip->Width() == 20 && tip->Height() == 20);
    for (uint8_t value : tip->Mask()) {
        assert(value == 255);
    }

    // Textura: a cor da camada vira máscara (cinza); fora da seleção fica neutra.
    auto texture = BrushMaskFromSelection(canvas, true);
    assert(texture && texture->Width() == 20 && texture->Height() == 20);
    const uint8_t inked = texture->Mask()[10 * 20 + 10];
    assert(inked > 40 && inked < 160);   // marrom escuro: cinza alto, mas não branco

    canvas.GetSelection().SelectRect(RectI(0, 0, 10, 10));   // região vazia
    auto empty = BrushMaskFromSelection(canvas, false);
    assert(empty && empty->Width() == 10 && empty->Height() == 10);
    for (uint8_t value : empty->Mask()) {
        assert(value == 0);
    }
}

void TestDrawBrushImport() {
    std::cout << "[15] importar .drawbrush: id novo e mascara no preset, sem PNG (F21c/F21i)\n";
    BrushPreset preset;
    preset.id = "builtin_oil_pigment";   // id de embutido: não pode ser reutilizado
    preset.name = "Pincel importado";
    preset.params.custom_tip = BrushTip::FromMask(6, 6, std::vector<uint8_t>(36, 210), "ponta");

    QTemporaryDir dir;
    const QString path = dir.filePath("teste.drawbrush");
    assert(SaveBrushFile(path.toStdString(), preset));

    const BrushImportReport report = ImportBrushFile(path);
    assert(report.ok && report.presets.size() == 1 && report.error.isEmpty());
    const BrushPreset& imported = report.presets[0];
    assert(imported.id != preset.id && imported.id.rfind("import_", 0) == 0);
    assert(imported.name == preset.name && imported.tip_image_path.empty());
    assert(imported.params.custom_tip && imported.params.custom_tip->Mask() == preset.params.custom_tip->Mask());
    assert(QDir(dir.path()).entryList(QDir::Files) == QStringList({"teste.drawbrush"}));   // nada gravado ao lado
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestOpenChangesNothing();
    TestControlsAndRestore();
    TestVisibility();
    TestPreviewMatchesEngine();
    TestMasks();
    TestFrames();
    TestTextureRecipe();
    TestTipRecipe();
    TestThumbnail();
    TestSensors();
    TestSimulatedMouseInput();
    TestDuplicateAndCompare();
    TestToolPanelVisibility();
    TestSelectionSource();
    TestDrawBrushImport();
    std::cout << "OK\n";
    return 0;
}
