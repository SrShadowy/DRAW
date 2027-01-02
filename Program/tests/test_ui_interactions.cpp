#include "../src/ui/main_window/startmain.h"
#include "../src/brush/brush_engine.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/render/renderer.hpp"
#include "../src/render/tile_projection_cache.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/canvas/canvas_key_handler.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/ui/dialogs/canvas_resize_preview.hpp"
#include "../src/ui/dialogs/sheet_preview.hpp"
#include "../src/ui/dialogs/new_canvas_dialog.hpp"
#include "../src/ui/layers/layer_action_handler.hpp"
#include "../src/ui/layers/layer_batch_actions.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/layers/layer_reorder_handler.hpp"
#include "../src/ui/main_window/menu_builder.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QMetaObject>
#include <QThreadPool>
#include <QMenuBar>
#include <QMenu>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QTabBar>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QAction>
#include <QTimer>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

// Teto para o diálogo modal do teste 9 aparecer: se não aparecer, destrava e falha em vez de
// deixar o CTest inteiro esperar o timeout (o timer único de 30 ms perdia a janela no CI lento).
constexpr int kModalDialogWatchdogMs = 10000;

void SendMouseAction(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

void TestCanvasPointerKeyCropAndUndoRedo() {
    std::cout << "[Teste 1] Testando CanvasWidget pointer/key/crop/undo/redo..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();

    widget.SetActiveTool(ToolId::Pen);
    engine.SetActiveColor(Color32(255, 0, 0, 255));

    const QPointF center(200.0, 200.0);
    SendMouseAction(widget, QEvent::MouseButtonPress, center, Qt::LeftButton);
    SendMouseAction(widget, QEvent::MouseMove, center + QPointF(24.0, 12.0), Qt::LeftButton);
    SendMouseAction(widget, QEvent::MouseButtonRelease, center + QPointF(24.0, 12.0), Qt::NoButton);
    QApplication::processEvents();

    assert(widget.History().CanUndo());

    widget.Undo();
    assert(!widget.History().CanUndo());
    assert(widget.History().CanRedo());

    widget.Redo();
    assert(widget.History().CanUndo());

    widget.CropCanvas(RectI(16, 16, 196, 176));
    assert(canvas->Width() == 180);
    assert(canvas->Height() == 160);
    widget.Undo();
    assert(canvas->Width() == 256);
    assert(canvas->Height() == 256);

    // [ e ] e as teclas Ctrl do canvas saíram para os atalhos editáveis (KeymapManager): sem a
    // janela principal não há teclado de atalhos, então aqui valem os comandos. As teclas na
    // janela real: ShortcutsUi [6] e [9].
    const double initial_size = engine.Params().size;
    CanvasKeyHandler::StepBrushSize(widget, true);
    assert(engine.Params().size > initial_size);

    widget.SelectAll();
    assert(canvas->GetSelection().HasSelection());

    widget.Deselect();
    assert(!canvas->GetSelection().HasSelection());

    // Selecionar tudo e desmarcar são passos do histórico, como qualquer outra mutação.
    widget.Undo();
    assert(canvas->GetSelection().HasSelection());
    widget.Redo();
    assert(!canvas->GetSelection().HasSelection());

    widget.ToggleFlip();
    assert(widget.IsHorizontalFlipped());
}

void TestToolPanelAndLayerHandlers() {
    std::cout << "[Teste 2] Testando ToolPanelWidget e LayerActionHandler/LayerReorderHandler..." << std::endl;
    ToolPanelWidget panel;
    panel.SelectTool(ToolId::Marker);
    assert(panel.CurrentToolId() == ToolId::Marker);
    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::Eraser);
    panel.ToggleEraser();
    assert(panel.CurrentToolId() == ToolId::Marker);

    BrushParams custom;
    custom.size = 42.0;
    custom.density = 0.6;
    panel.SetBrushParams(custom);
    assert(panel.CurrentParams().size == 42.0);

    auto canvas = std::make_shared<Canvas>(128, 128, 300.0);
    HistoryManager history;
    LayerPanelWidget layer_panel(canvas);
    layer_panel.SetHistoryManager(&history);

    assert(canvas->LayerCount() == 1);
    LayerActionHandler::NewLayer(layer_panel, *canvas, &history);
    assert(canvas->LayerCount() == 2);

    const int top_id = canvas->GetLayer(1)->Id();
    canvas->SetActiveLayerIndex(1);
    LayerReorderHandler::MoveDown(layer_panel, *canvas, &history);
    assert(canvas->GetLayer(0)->Id() == top_id);

    LayerReorderHandler::MoveUp(layer_panel, *canvas, &history);
    assert(canvas->GetLayer(1)->Id() == top_id);

    LayerActionHandler::AddFolder(layer_panel, *canvas, &history);
    assert(canvas->LayerCount() == 3);

    LayerActionHandler::DeleteLayer(layer_panel, *canvas, &history);
    assert(canvas->LayerCount() == 2);
}

void TestStartMainMenusAndTabs(const QString& dir_path) {
    std::cout << "[Teste 3] Testando StartMain menus, abertura/fechamento de abas e dirty state..." << std::endl;
    const QString doc_a = dir_path + "/doc_a.draw";
    const QString doc_b = dir_path + "/doc_b.draw";
    {
        Canvas sample(128, 128, 300.0);
        assert(IsOk(DrawIO::Save(doc_a.toStdString(), sample)));
        assert(IsOk(DrawIO::Save(doc_b.toStdString(), sample)));
    }

    StartMain window;
    window.show();
    QApplication::processEvents();

    assert(window.menuBar() != nullptr);
    assert(!window.menuBar()->actions().isEmpty());

    QTabBar* tabs = window.centralWidget() ? window.centralWidget()->findChild<QTabBar*>() : nullptr;
    assert(tabs != nullptr);
    assert(tabs->count() == 1);

    assert(DocumentController::OpenFilePath(window, doc_a));
    assert(tabs->count() == 1);
    assert(DocumentController::OpenFilePath(window, doc_b));
    QApplication::processEvents();
    assert(tabs->count() == 2);

    window.MarkDocumentModified();
    assert(window.windowTitle().startsWith("DRAW - * "));

    window.OnSaveFile();
    assert(!window.windowTitle().startsWith("DRAW - * "));

    window.OnCloseActiveTab();
    QApplication::processEvents();
    assert(tabs->count() == 1);
}

void FillSolidTile(Layer& layer, int32_t tx, int32_t ty, Color32 color) {
    Tile* t = layer.Grid().GetOrCreateTile(tx, ty);
    assert(t != nullptr);
    std::fill_n(t->Data(), Tile::PIXEL_COUNT, color);
    layer.BumpRevision();
}

void TestAppearanceCacheAndMetadataSignals(const QString& dir_path) {
    std::cout << "[Teste 4] Testando F3 (RecompositeAppearance, culling, TileProjectionCache e sinais granulares)..." << std::endl;

    // 4a. Preservação de TileProjectionCache, culling de tiles fora da viewport, equivalência visual e ocultação
    {
        auto canvas = std::make_shared<Canvas>(2048, 2048, 300.0);
        canvas->AddLayer("Mid", LayerType::Raster);
        canvas->AddLayer("Top", LayerType::Raster);

        // Tile (4,4) no centro (visível na viewport 256x256 @ 100%) e tile (0,0) fora da viewport
        FillSolidTile(*canvas->GetLayer(0), 4, 4, Color32(200, 50, 50, 255));
        FillSolidTile(*canvas->GetLayer(0), 0, 0, Color32(200, 50, 50, 255));
        FillSolidTile(*canvas->GetLayer(1), 4, 4, Color32(50, 200, 50, 180));
        FillSolidTile(*canvas->GetLayer(2), 4, 4, Color32(40, 80, 240, 220));
        FillSolidTile(*canvas->GetLayer(2), 0, 0, Color32(40, 80, 240, 220));
        canvas->SetActiveLayerIndex(2);

        BrushEngine brush_a;
        Renderer renderer_a(1);
        CanvasWidget cw_fast(canvas, brush_a, renderer_a);
        cw_fast.resize(256, 256);
        cw_fast.SetZoom(1.0f);
        cw_fast.RecompositeAll();
        assert(cw_fast.TileCache().size() == 2);

        renderer_a.ResetCacheStats();
        canvas->GetLayer(2)->SetOpacity(0.45f);
        cw_fast.RecompositeAppearance();

        const auto stats = renderer_a.TotalCacheStats();
        assert(stats.hits >= 1);
        assert(cw_fast.TileCache().contains(MakeTileKey(4, 4)));
        assert(!cw_fast.TileCache().contains(MakeTileKey(0, 0)));

        // Equivalência pixel a pixel no tile visível contra RecompositeAll em estado idêntico
        BrushEngine brush_b;
        Renderer renderer_b(1);
        CanvasWidget cw_ref(canvas, brush_b, renderer_b);
        cw_ref.resize(256, 256);
        cw_ref.SetZoom(1.0f);
        cw_ref.RecompositeAll();

        const auto it_fast = cw_fast.TileCache().find(MakeTileKey(4, 4));
        const auto it_ref = cw_ref.TileCache().find(MakeTileKey(4, 4));
        assert(it_fast != cw_fast.TileCache().end() && it_ref != cw_ref.TileCache().end());
        assert(it_fast->second == it_ref->second);

        // Tile visível exclusivo de uma camada é removido do tile_cache_ quando a camada é ocultada
        canvas->GetLayer(0)->SetVisible(false);
        canvas->GetLayer(1)->SetVisible(false);
        FillSolidTile(*canvas->GetLayer(2), 3, 4, Color32(255, 255, 0, 255));
        cw_fast.RecompositeAll();
        assert(cw_fast.TileCache().contains(MakeTileKey(4, 4)));
        canvas->GetLayer(2)->SetVisible(false);
        cw_fast.RecompositeAppearance();
        assert(!cw_fast.TileCache().contains(MakeTileKey(4, 4)));
    }

    // 4b. HandleLayerClick e metadados no StartMain não disparam RecompositeAll nem marcam sujo no clique
    {
        const QString doc_path = dir_path + "/f3_meta.draw";
        {
            Canvas sample(256, 256, 300.0);
            sample.AddLayer("L2", LayerType::Raster);
            assert(IsOk(DrawIO::Save(doc_path.toStdString(), sample)));
        }

        StartMain window;
        window.show();
        QApplication::processEvents();
        assert(DocumentController::OpenFilePath(window, doc_path));
        QApplication::processEvents();
        assert(!window.windowTitle().startsWith("DRAW - * "));

        auto* lp = window.GetLayerPanelWidget();
        auto canvas = window.ActiveCanvas();
        assert(lp != nullptr && canvas != nullptr);

        int changed_count = 0;
        int appearance_count = 0;
        int metadata_count = 0;
        QObject::connect(lp, &LayerPanelWidget::layerChanged, [&changed_count]() { ++changed_count; });
        QObject::connect(lp, &LayerPanelWidget::layerAppearanceChanged, [&appearance_count]() { ++appearance_count; });
        QObject::connect(lp, &LayerPanelWidget::layerMetadataChanged, [&metadata_count]() { ++metadata_count; });

        lp->HandleLayerClick(0, Qt::NoModifier);
        QApplication::processEvents();
        assert(changed_count == 0);
        assert(appearance_count == 0);
        assert(metadata_count == 0);
        assert(!window.windowTitle().startsWith("DRAW - * "));

        LayerBatchActions::ApplyLockAlpha(*lp, *canvas, &window.GetCanvasWidget()->History(), true);
        QApplication::processEvents();
        assert(changed_count == 0);
        assert(appearance_count == 0);
        assert(metadata_count == 1);
        assert(window.windowTitle().startsWith("DRAW - * "));

        window.OnSaveFile();
        assert(!window.windowTitle().startsWith("DRAW - * "));
        LayerBatchActions::ApplyColorTag(*lp, *canvas, canvas->ActiveLayer(), 0xFF00AA00u);
        QApplication::processEvents();
        assert(changed_count == 0);
        assert(appearance_count == 0);
        assert(metadata_count == 2);
        assert(window.windowTitle().startsWith("DRAW - * "));

        LayerBatchActions::ApplyOpacity(*lp, *canvas, &window.GetCanvasWidget()->History(), 60);
        QApplication::processEvents();
        assert(changed_count == 0);
        assert(appearance_count == 1);
    }
}

void TestCanvasOverlayRendererZoomFiltering() {
    std::cout << "[Teste 5] Testando CanvasOverlayRenderer::NeedsSmoothFilter..." << std::endl;
    ViewState vs;

    // 100% (1:1) sem rotação -> desliga filtro bilinear (otimização de blit, sem alteração de pixel)
    vs.zoom = 1.0;
    vs.rotation_rad = 0.0;
    assert(!CanvasOverlayRenderer::NeedsSmoothFilter(vs));

    // Redução (< 1.0) -> liga filtro bilinear (evita perda de traços finos)
    vs.zoom = 0.5;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 0.75;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));

    // Zooms fracionários moderados (108%, 109%, 125%, 150%, 200%) -> liga filtro bilinear
    // para eliminar o efeito escadinha / pulos de pixel irregulares (beating artifacts)
    vs.zoom = 1.08;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 1.09;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 1.25;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 1.50;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 2.00;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 2.99;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));

    // Alto zoom (>= 3.0) sem rotação -> desliga filtro bilinear para exibir grade de pixels nítida
    vs.zoom = 3.0;
    assert(!CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 4.0;
    assert(!CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 8.0;
    assert(!CanvasOverlayRenderer::NeedsSmoothFilter(vs));

    // Rotação ativa -> sempre liga filtro bilinear para evitar serrilhado em eixos inclinados
    vs.zoom = 1.0;
    vs.rotation_rad = 0.1;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
    vs.zoom = 4.0;
    vs.rotation_rad = 0.1;
    assert(CanvasOverlayRenderer::NeedsSmoothFilter(vs));
}

void TestStartMainLayout1366x768() {
    std::cout << "[Teste 6] Testando layout e redimensionamento em resoluções como 1366x768 / 1280x720..." << std::endl;
    StartMain window;
    window.resize(1366, 768);
    window.show();
    QApplication::processEvents();

    assert(window.minimumSizeHint().width() <= 1280);
    assert(window.minimumSizeHint().height() <= 600);
    assert(window.width() <= 1366);
    assert(window.height() <= 768);
    assert(window.GetCanvasWidget() != nullptr);
    assert(window.GetCanvasWidget()->width() > 300);

    // Testa redimensionamento para altura de trabalho útil (ex: barra de tarefas do Windows)
    window.resize(1366, 728);
    QApplication::processEvents();
    assert(window.width() <= 1366);
    assert(window.height() <= 728);

    // Testa redimensionamento para 1280x720
    window.resize(1280, 720);
    QApplication::processEvents();
    assert(window.width() <= 1280);
    assert(window.height() <= 720);
    assert(window.GetCanvasWidget()->width() > 200);
}

void TestAutosaveProgressOverlay() {
    std::cout << "[Teste 7] Autosave avisa no mesmo overlay do 'Aplicando...' durante o save..." << std::endl;
    StartMain window;
    window.show();
    QApplication::processEvents();

    CanvasBusyOverlay* overlay = window.GetCanvasWidget()->BusyOverlay();
    assert(overlay != nullptr);
    assert(!overlay->IsBusy());

    window.MarkDocumentModified(0);

    // SnapshotSaveStarted e emitido DENTRO de SaveSnapshot, ou seja, no momento em que o
    // DrawIO::Save (sincrono) vai comecar. Prova que a notificacao esta visivel ANTES do bloqueio.
    bool visible_during_save = false;
    QString text_during_save;
    QObject::connect(window.GetAutosaveManager(), &AutosaveManager::SnapshotSaveStarted,
                     &window, [&](int) {
                         visible_during_save = overlay->IsBusy();
                         text_during_save = overlay->Text();
                     });

    const bool invoked = QMetaObject::invokeMethod(&window, "RunAutosave", Qt::DirectConnection);
    assert(invoked);
    assert(visible_during_save);
    assert(text_during_save == "Salvando automaticamente...");
    // O save agora e assincrono: o overlay so esconde em AllSnapshotsFinished, que chega
    // enfileirado na UI depois do worker. Drena o pool e a fila de eventos antes de conferir.
    QThreadPool::globalInstance()->waitForDone();
    for (int i = 0; i < 20; ++i) {
        QApplication::processEvents();
    }
    assert(!overlay->IsBusy());

    // Segundo tique sem nada novo: o documento continua sujo, mas igual ao snapshot gravado. Não
    // agenda outro (nem mostra o aviso); marcar modificado de novo volta a agendar.
    int saves_started = 0;
    QObject::connect(window.GetAutosaveManager(), &AutosaveManager::SnapshotSaveStarted,
                     &window, [&saves_started](int) { ++saves_started; });
    assert(QMetaObject::invokeMethod(&window, "RunAutosave", Qt::DirectConnection));
    assert(saves_started == 0);
    assert(!overlay->IsBusy());

    window.MarkDocumentModified(0);
    assert(QMetaObject::invokeMethod(&window, "RunAutosave", Qt::DirectConnection));
    assert(saves_started == 1);
    QThreadPool::globalInstance()->waitForDone();
    for (int i = 0; i < 20; ++i) {
        QApplication::processEvents();
    }
    assert(!overlay->IsBusy());

    // A janela é destruída sem closeEvent. Sem encerrar a sessão, o diário fica como o de uma queda e
    // a próxima StartMain abre a pergunta modal de recuperação 100 ms depois: em máquina lenta (CI)
    // o teste travava nela até o teto do CTest.
    assert(!window.GetAutosaveManager()->HasUnrecoveredSession());
    window.GetAutosaveManager()->OnCleanShutdown();
    assert(!AutosaveManager().HasUnrecoveredSession());
}

void TestCanvasResizeUi() {
    std::cout << "[Teste 9] Testando Tamanho do Canvas na UI (diálogo e CanvasWidget::ResizeCanvas)..."
              << std::endl;

    // 1. O formulário do Novo Canvas é reusado: pré-preenche tamanho/DPI, esconde a cor de fundo
    //    e mostra a âncora. "Aplicar" (Ok) continua aceitando.
    NewCanvasDialog dlg;
    dlg.ConfigureForResize(800, 600, 150.0);
    assert(dlg.CanvasWidth() == 800);
    assert(dlg.CanvasHeight() == 600);
    assert(dlg.CanvasDpi() == 150.0);
    assert(dlg.SelectedAnchor() == CanvasAnchor::TopLeft);

    auto* anchor = dlg.findChild<QComboBox*>("comboAnchor");
    assert(anchor != nullptr && anchor->isVisibleTo(&dlg));
    anchor->setCurrentIndex(1);
    assert(dlg.SelectedAnchor() == CanvasAnchor::Center);

    for (const char* only_new : {"comboBackground", "comboMargins", "sheetPreview"}) {
        auto* field = dlg.findChild<QWidget*>(only_new);
        assert(field != nullptr && !field->isVisibleTo(&dlg));
    }

    // 1b. F44c: trava de proporção (nos dois campos, no inverter e na predefinição) e prévia.
    dlg.show();
    QApplication::processEvents();
    auto* lock = dlg.findChild<QCheckBox*>("checkLockRatio");
    auto* preview = dlg.findChild<CanvasResizePreview*>("resizePreview");
    auto* legend = dlg.findChild<QLabel*>("labelPreview");
    auto* width_box = dlg.findChild<QSpinBox*>("spinWidth");
    auto* height_box = dlg.findChild<QSpinBox*>("spinHeight");
    assert(lock && lock->isVisible() && !lock->isChecked() && preview && preview->isVisible() && legend);
    const auto click = [](QWidget& target) {
        const QPointF at(8, target.height() / 2.0);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, at, target.mapToGlobal(at), Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&target, &event);
        }
    };
    const auto sized = [&](int w, int h) { return dlg.CanvasWidth() == w && dlg.CanvasHeight() == h; };
    width_box->setValue(1000);
    assert(sized(1000, 600));   // sem a trava, um não mexe no outro
    width_box->setValue(800);
    click(*lock);
    assert(lock->isChecked());
    width_box->setValue(1600);
    assert(sized(1600, 1200));
    height_box->setValue(300);
    assert(sized(400, 300));
    width_box->setValue(401);   // ida e volta não acumula arredondamento
    width_box->setValue(1600);
    assert(sized(1600, 1200));
    click(*dlg.findChild<QPushButton*>("btnSwap"));
    assert(sized(1200, 1600));
    width_box->setValue(600);
    assert(sized(600, 800));
    dlg.findChild<QComboBox*>("comboPresets")->setCurrentIndex(1);
    assert(sized(1920, 1080));
    width_box->setValue(960);
    assert(sized(960, 540));
    click(*lock);

    const auto inside = [&](const CanvasResizePreview::Sheets& s) {
        return QRectF(preview->rect()).contains(s.now) && QRectF(preview->rect()).contains(s.resized);
    };
    QImage drawing(80, 60, QImage::Format_ARGB32_Premultiplied);
    drawing.fill(Qt::green);
    dlg.SetPreviewDocument(drawing, Qt::white);
    width_box->setValue(400);
    height_box->setValue(600);
    anchor->setCurrentIndex(0);   // canto: perde a metade direita
    CanvasResizePreview::Sheets sheets = preview->SheetRects();
    assert(inside(sheets) && preview->LosesContent() && legend->text().contains("descartada"));
    assert(std::abs(sheets.resized.width() * 2 - sheets.now.width()) < 0.01);
    assert(std::abs(sheets.resized.left() - sheets.now.left()) < 0.01);
    QImage shot = preview->grab().toImage();
    const auto color_at = [&](double x, double y) { return shot.pixelColor(QPointF(x, y).toPoint()); };
    const double middle = sheets.now.center().y();
    assert(color_at(sheets.now.left() + sheets.now.width() / 4, middle) == QColor(Qt::green));
    assert(color_at(sheets.now.right() - sheets.now.width() / 4, middle) != QColor(Qt::green));
    anchor->setCurrentIndex(1);   // centro: perde um quarto de cada lado
    sheets = preview->SheetRects();
    assert(inside(sheets) && std::abs(sheets.resized.center().x() - sheets.now.center().x()) < 0.01);
    width_box->setValue(1600);
    height_box->setValue(1200);
    sheets = preview->SheetRects();
    assert(inside(sheets) && !preview->LosesContent() && sheets.resized.contains(sheets.now));
    shot = preview->grab().toImage();
    assert(color_at(sheets.now.center().x(), middle) == QColor(Qt::green));
    assert(color_at(sheets.resized.left() + 6, middle) == QColor(Qt::white));   // papel novo
    dlg.hide();
    NewCanvasDialog fresh;   // o de Novo Canvas mostra a folha, não a comparação
    fresh.show();
    assert(!fresh.findChild<QCheckBox*>("checkLockRatio")->isVisible());
    assert(!fresh.findChild<QGroupBox*>("groupPreview")->isVisible());
    auto* sheet = fresh.findChild<SheetPreview*>("sheetPreview");
    auto* fresh_presets = fresh.findChild<QComboBox*>("comboPresets");
    assert(sheet->isVisible() && sheet->SheetRect().width() > sheet->SheetRect().height());
    click(*fresh.findChild<QPushButton*>("btnSwap"));   // de pé: já não é a predefinição Full HD
    assert(fresh.CanvasWidth() == 1080 && fresh.CanvasHeight() == 1920 && fresh_presets->currentIndex() == 0);
    assert(sheet->SheetRect().width() < sheet->SheetRect().height());
    assert(QRectF(sheet->rect()).contains(sheet->SheetRect()));
    fresh_presets->setCurrentIndex(2);
    assert(fresh.CanvasWidth() == 3840 && fresh_presets->currentIndex() == 2);
    fresh.findChild<QComboBox*>("comboBackground")->setCurrentIndex(1);
    assert(fresh.BackgroundColor().alpha() == 0);
    fresh.hide();

    // 2. CanvasWidget::ResizeCanvas registra um passo de desfazer e preserva o conteúdo.
    auto canvas = std::make_shared<Canvas>(100, 100, 72.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    canvas->GetLayer(0)->Grid().SetPixel(10, 10, Color32(255, 0, 0, 255));

    widget.ResizeCanvas(200, 160, CanvasAnchor::Center, 150.0);
    assert(canvas->Width() == 200 && canvas->Height() == 160);
    assert(canvas->DPI() == 150.0);
    assert(canvas->GetLayer(0)->Grid().GetPixel(60, 40).a == 255);
    assert(widget.History().CanUndo());

    widget.Undo();
    assert(canvas->Width() == 100 && canvas->Height() == 100);
    assert(canvas->DPI() == 72.0);
    assert(canvas->GetLayer(0)->Grid().GetPixel(10, 10).a == 255);

    widget.Redo();
    assert(canvas->Width() == 200 && canvas->Height() == 160);
    assert(canvas->GetLayer(0)->Grid().GetPixel(60, 40).a == 255);

    // 3. Caminho completo: menu Imagem → Tamanho do Canvas abre o diálogo preenchido e aplica.
    StartMain window;
    window.show();
    QApplication::processEvents();
    auto active_canvas = window.ActiveCanvas();
    auto* active_widget = window.GetCanvasWidget();
    assert(active_canvas && active_widget);
    const int32_t old_w = active_canvas->Width();
    const int32_t old_h = active_canvas->Height();

    auto* action = window.findChild<QAction*>("actionTamanhoDoCanvas");
    assert(action != nullptr && window.findChild<QMenu*>("menuImagem") != nullptr);

    bool saw_dialog = false;
    bool dialog_failed = false;
    QTimer dialog_poll;
    dialog_poll.setInterval(10);
    QObject::connect(&dialog_poll, &QTimer::timeout, &window, [&]() {
        // Não depende de activeModalWidget/offscreen: o diálogo é filho de StartMain enquanto o
        // exec() está aberto. O laço tenta até a janela existir e estar visível.
        auto* dialog = window.findChild<NewCanvasDialog*>();
        if (!dialog || !dialog->isVisible()) {
            return;
        }
        dialog_poll.stop();
        saw_dialog = true;
        // O diálogo vem preenchido com o tamanho atual do documento.
        auto* spin_w = dialog->findChild<QSpinBox*>("spinWidth");
        auto* spin_h = dialog->findChild<QSpinBox*>("spinHeight");
        assert(spin_w && spin_h);
        assert(spin_w->value() == old_w && spin_h->value() == old_h);
        assert(dialog->findChild<CanvasResizePreview*>()->isVisible());
        spin_w->setValue(old_w + 64);
        spin_h->setValue(old_h + 48);
        dialog->accept();
    });
    QTimer watchdog;
    watchdog.setSingleShot(true);
    watchdog.setInterval(kModalDialogWatchdogMs);
    QObject::connect(&watchdog, &QTimer::timeout, &window, [&]() {
        dialog_failed = true;
        if (auto* dialog = window.findChild<NewCanvasDialog*>()) {
            dialog->reject();   // sair do exec para o teste falhar, não o CTest inteiro
        }
    });
    dialog_poll.start();
    watchdog.start();
    action->trigger();
    watchdog.stop();
    dialog_poll.stop();

    assert(saw_dialog && !dialog_failed);
    assert(active_canvas->Width() == old_w + 64);
    assert(active_canvas->Height() == old_h + 48);
    assert(active_widget->History().CanUndo());

    active_widget->Undo();
    assert(active_canvas->Width() == old_w);
    assert(active_canvas->Height() == old_h);
}

void TestQuickBarAndViewportShortcuts() {
    std::cout << "[Teste 8] Testando QuickBar (rotacao normalizada, Espelho) e atalhos B/P/H..." << std::endl;
    StartMain window;
    window.resize(1100, 750);
    window.show();
    QApplication::processEvents();

    auto* cw = window.GetCanvasWidget();
    auto* qb = window.GetQuickBarWidget();
    assert(cw && qb);

    // 0. Arquivo/Undo/Redo da QuickBar precisam ter receptor: antes o sinal era emitido e o
    //    clique nao fazia nada. Undo/Redo dao para conferir sem abrir dialogo modal.
    auto canvas = window.ActiveCanvas();
    auto* layer_panel = window.GetLayerPanelWidget();
    assert(canvas && layer_panel);
    const size_t layers_before = canvas->LayerCount();
    layer_panel->OnNewLayerClicked();
    QApplication::processEvents();
    assert(canvas->LayerCount() == layers_before + 1);
    emit qb->undoRequested();
    QApplication::processEvents();
    assert(canvas->LayerCount() == layers_before);
    emit qb->redoRequested();
    QApplication::processEvents();
    assert(canvas->LayerCount() == layers_before + 1);

    // Janela estreita: a barra rola, mas nenhum botão fica menor que o próprio texto.
    const QSize wide = window.size();
    window.resize(window.minimumSizeHint().width(), wide.height());
    QApplication::processEvents();
    for (const QPushButton* button : qb->findChildren<QPushButton*>()) {
        const int text_width = button->fontMetrics().horizontalAdvance(button->text());
        assert(button->contentsRect().width() >= text_width);
        assert(button->text().size() <= 2 || button->width() >= button->sizeHint().width());
    }
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!shots.isEmpty()) {
        qb->grab().save(shots + "/quick_bar_narrow.png");
    }
    window.resize(wide);
    QApplication::processEvents();

    // 1. Espelho via QuickBar nao pode dar duplo toggle.
    assert(!cw->IsHorizontalFlipped());
    emit qb->flipToggled();
    QApplication::processEvents();
    assert(cw->IsHorizontalFlipped());
    emit qb->flipToggled();
    QApplication::processEvents();
    assert(!cw->IsHorizontalFlipped());
    constexpr double kPi = 3.14159265358979323846;

    // 2. Rotacao via QuickBar anda de 15 em 15 graus e normaliza em (-180, 180].
    emit qb->rotateCwRequested();
    QApplication::processEvents();
    const double one_step_deg = cw->ViewportRotation() * 180.0 / kPi ;
    assert(std::abs(one_step_deg - 15.0) < 0.01);

    for (int i = 0; i < 30; ++i) {
        emit qb->rotateCwRequested();
    }
    QApplication::processEvents();
    const double wrapped_deg = cw->ViewportRotation() * 180.0 / kPi;
    assert(wrapped_deg > -180.01 && wrapped_deg <= 180.01);

    // 3. Atalhos B -> Brush (Pincel), P -> Pen (Caneta), H -> Espelhar Horizontal.
    QKeyEvent key_b(QEvent::KeyPress, Qt::Key_B, Qt::NoModifier);
    QApplication::sendEvent(cw, &key_b);
    QApplication::processEvents();
    assert(cw->ActiveToolId() == ToolId::Brush);

    QKeyEvent key_p(QEvent::KeyPress, Qt::Key_P, Qt::NoModifier);
    QApplication::sendEvent(cw, &key_p);
    QApplication::processEvents();
    assert(cw->ActiveToolId() == ToolId::Pen);

    QAction* act_flip = nullptr;
    for (QAction* act : window.findChildren<QAction*>()) {
        if (act->shortcut() == QKeySequence(Qt::Key_H)) {
            act_flip = act;
            break;
        }
    }
    assert(act_flip);
    act_flip->trigger();
    QApplication::processEvents();
    assert(cw->IsHorizontalFlipped());
}

// F19: airbrush com o mouse parado — sem eventos, o timer repete o último ponto com o tempo avançado.
void TestAirbrushWithMouseHeldStill() {
    std::cout << "[Teste 9] Airbrush continua carimbando com o mouse parado..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    BrushParams params = engine.Params();
    params.size = 8.0;
    params.airbrush = true;
    params.airbrush_rate = 200.0;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);

    SendMouseAction(widget, QEvent::MouseButtonPress, QPointF(200.0, 200.0), Qt::LeftButton);
    const std::size_t at_press = engine.StrokeDabCount();
    QElapsedTimer held;
    held.start();
    while (held.elapsed() < 300) {   // ~60 carimbos esperados a 200/s
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    const std::size_t after_hold = engine.StrokeDabCount();
    SendMouseAction(widget, QEvent::MouseButtonRelease, QPointF(200.0, 200.0), Qt::NoButton);
    QApplication::processEvents();
    assert(after_hold >= at_press + 20);

    // Sem airbrush, o mesmo gesto não deposita nada além do toque inicial.
    params.airbrush = false;
    engine.SetParams(params);
    SendMouseAction(widget, QEvent::MouseButtonPress, QPointF(100.0, 100.0), Qt::LeftButton);
    const std::size_t plain_press = engine.StrokeDabCount();
    held.restart();
    while (held.elapsed() < 150) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    assert(engine.StrokeDabCount() == plain_press);
    SendMouseAction(widget, QEvent::MouseButtonRelease, QPointF(100.0, 100.0), Qt::NoButton);
    QApplication::processEvents();
}

// Regressão (2026-12-12): mouse sem fio dormindo/reconectando pode perder o soltar. O traço
// precisa terminar no próximo mover sem botão, e não ficar preso pintando a cada movimento.
void TestLostMouseReleaseEndsOrphanStroke() {
    std::cout << "[Teste] Soltar perdido: mover sem botão encerra o traço órfão..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    engine.SetStabilizerLevel(0);

    SendMouseAction(widget, QEvent::MouseButtonPress, QPointF(120.0, 120.0), Qt::LeftButton);
    QApplication::processEvents();
    assert(engine.IsInStroke());
    SendMouseAction(widget, QEvent::MouseMove, QPointF(160.0, 130.0), Qt::NoButton);
    QApplication::processEvents();
    assert(!engine.IsInStroke());

    // A entrada seguinte vale de novo.
    SendMouseAction(widget, QEvent::MouseButtonPress, QPointF(180.0, 160.0), Qt::LeftButton);
    QApplication::processEvents();
    assert(engine.IsInStroke());
    SendMouseAction(widget, QEvent::MouseButtonRelease, QPointF(200.0, 180.0), Qt::NoButton);
    QApplication::processEvents();
    assert(!engine.IsInStroke());
}

// Mesmo problema sem nenhum mover no meio: a próxima pressão chega com o traço anterior aberto.
// O órfão vira um passo de desfazer e o traço novo começa do zero.
void TestRepeatedPressEndsOrphanStroke() {
    std::cout << "[Teste] Pressão sem soltar anterior confirma o traço órfão..." << std::endl;
    auto canvas = std::make_shared<Canvas>(256, 256, 300.0);
    BrushEngine engine;
    Renderer renderer(1);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    engine.SetStabilizerLevel(0);

    SendMouseAction(widget, QEvent::MouseButtonPress, QPointF(120.0, 120.0), Qt::LeftButton);
    QApplication::processEvents();
    assert(engine.IsInStroke());
    assert(!widget.History().CanUndo());   // traço aberto: ainda não confirmado

    SendMouseAction(widget, QEvent::MouseButtonPress, QPointF(150.0, 150.0), Qt::LeftButton);
    QApplication::processEvents();
    assert(engine.IsInStroke());           // traço novo em andamento
    assert(widget.History().CanUndo());    // o órfão foi confirmado

    SendMouseAction(widget, QEvent::MouseButtonRelease, QPointF(170.0, 170.0), Qt::NoButton);
    QApplication::processEvents();
    assert(!engine.IsInStroke());
}

// O traço recompõe na tela só o trecho carimbado de cada ladrilho. O cache de ladrilhos que sobra
// tem de ser igual ao de uma recomposição completa do mesmo documento, pintando na camada de baixo
// com outras por cima e entrando num ladrilho que ainda não tinha imagem.
void TestStrokeTileCacheMatchesFullRecomposite() {
    std::cout << "[Teste 10] Traço com composição parcial deixa a tela igual à recomposição completa..." << std::endl;
    auto canvas = std::make_shared<Canvas>(512, 512, 300.0);
    canvas->AddLayer("Mid", LayerType::Raster);
    canvas->AddLayer("Top", LayerType::Raster);
    FillSolidTile(*canvas->GetLayer(0), 0, 0, Color32(200, 50, 50, 255));
    FillSolidTile(*canvas->GetLayer(1), 0, 0, Color32(50, 200, 50, 180));
    FillSolidTile(*canvas->GetLayer(1), 1, 0, Color32(50, 200, 50, 180));
    FillSolidTile(*canvas->GetLayer(2), 0, 0, Color32(40, 80, 240, 120));
    FillSolidTile(*canvas->GetLayer(2), 0, 1, Color32(40, 80, 240, 120));
    canvas->GetLayer(1)->SetBlendMode(BlendMode::Multiply);
    canvas->SetActiveLayerIndex(0);

    BrushEngine engine;
    Renderer renderer(2);
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(512, 512);
    widget.SetZoom(1.0f);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Pen);
    BrushParams params = engine.Params();
    params.size = 30.0;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(250, 220, 30, 255));
    widget.RecompositeAll();
    assert(!widget.TileCache().contains(MakeTileKey(1, 1)));   // o traço termina num ladrilho sem imagem

    // Diagonal pelos quatro ladrilhos; cada grab() pinta o widget no meio do traço (caminho parcial).
    constexpr int kSteps = 24;
    const QPointF from(60.0, 70.0);
    const QPointF to(450.0, 440.0);
    SendMouseAction(widget, QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= kSteps; ++i) {
        const QPointF pos = from + (to - from) * (static_cast<double>(i) / kSteps);
        SendMouseAction(widget, QEvent::MouseMove, pos, Qt::LeftButton);
        (void)widget.grab();
    }
    SendMouseAction(widget, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QApplication::processEvents();
    (void)widget.grab();
    assert(widget.History().CanUndo());

    BrushEngine reference_engine;
    Renderer reference_renderer(1);
    CanvasWidget reference(canvas, reference_engine, reference_renderer);
    reference.resize(512, 512);
    reference.SetZoom(1.0f);
    reference.RecompositeAll();

    assert(widget.TileCache().size() == reference.TileCache().size());
    assert(widget.TileCache().contains(MakeTileKey(1, 1)));
    for (const auto& [key, expected] : reference.TileCache()) {
        const auto painted = widget.TileCache().find(key);
        assert(painted != widget.TileCache().end());
        assert(painted->second == expected);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());

    QApplication app(argc, argv);

    TestCanvasPointerKeyCropAndUndoRedo();
    TestToolPanelAndLayerHandlers();
    TestStartMainMenusAndTabs(temp_home.path());
    TestAppearanceCacheAndMetadataSignals(temp_home.path());
    TestCanvasOverlayRendererZoomFiltering();
    TestStartMainLayout1366x768();
    TestAutosaveProgressOverlay();
    TestCanvasResizeUi();
    TestQuickBarAndViewportShortcuts();
    TestAirbrushWithMouseHeldStill();
    TestLostMouseReleaseEndsOrphanStroke();
    TestRepeatedPressEndsOrphanStroke();
    TestStrokeTileCacheMatchesFullRecomposite();

    std::cout << "Todos os testes de UiInteractions passaram com sucesso!" << std::endl;
    return 0;
}
