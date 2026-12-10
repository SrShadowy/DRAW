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
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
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

    // Salvar: PNG gravado e relido dá a mesma máscara.
    QTemporaryDir dir;
    assert(dlg.SaveDrawnMasks(dir.path()));
    const BrushPreset saved = dlg.GetPreset();
    assert(QFileInfo::exists(QString::fromStdString(saved.tip_image_path)));
    assert(QFileInfo::exists(QString::fromStdString(saved.texture_path)));
    const auto tip_back = BrushTipFromImageFile(saved.tip_image_path);
    const auto tex_back = TextureFromFile(QString::fromStdString(saved.texture_path));
    assert(tip_back && tip_back->Mask() == tip_editor->Mask());
    assert(tex_back && tex_back->Mask() == tex_editor->Mask());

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

    QTemporaryDir dir;
    assert(dlg.SaveDrawnMasks(dir.path()));
    const BrushPreset saved = dlg.GetPreset();
    assert(saved.tip_frame_paths.size() == 3 && saved.tip_frame_paths[0] == saved.tip_image_path);
    for (size_t i = 0; i < saved.tip_frame_paths.size(); ++i) {
        const auto back = BrushTipFromImageFile(saved.tip_frame_paths[i]);
        assert(back && back->Mask() == saved.params.tip_frames[i]->Mask());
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
    std::cout << "OK\n";
    return 0;
}
