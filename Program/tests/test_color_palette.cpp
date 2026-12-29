// F30 — cores recentes e paleta de imagem: determinismo da extracao, round-trip no settings.bin
// (apendice DRAWPLT1) e clicar numa amostra so emite a cor, sem tocar em nenhum documento.
#include "../src/io/user_settings_io.hpp"
#include "../src/io/user_settings_palette_io.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <QPoint>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void TestExtractionAndStorage() {
    std::cout << "[1] extracao deterministica e apendice DRAWPLT1..." << std::endl;
    // 3 vermelhos, 2 azuis, 1 verde e 1 transparente (ignorado): ordem por contagem.
    std::array<uint8_t, 7 * 4> pixels{};
    const auto put = [&pixels](size_t i, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        pixels[i * 4] = r;
        pixels[i * 4 + 1] = g;
        pixels[i * 4 + 2] = b;
        pixels[i * 4 + 3] = a;
    };
    put(0, 255, 0, 0, 255);
    put(1, 255, 0, 0, 255);
    put(2, 255, 0, 0, 255);
    put(3, 0, 0, 255, 255);
    put(4, 0, 0, 255, 255);
    put(5, 0, 255, 0, 255);
    put(6, 9, 9, 9, 0);
    const auto palette = ExtractPalette(pixels.data(), pixels.size() / 4, 16);
    assert(palette.size() == 3);
    assert(palette[0] == Color32(255, 0, 0, 255));
    assert(palette[1] == Color32(0, 0, 255, 255));
    assert(palette[2] == Color32(0, 255, 0, 255));

    QTemporaryDir dir;
    assert(dir.isValid());
    UserSettingsStore store;
    store.Initialize(dir.path());   // false quando o arquivo ainda nao existe (fabrica)
    PaletteData data;
    data.recent_colors = {Color32(12, 200, 90, 255)};
    data.image_palette = palette;
    UserSettings settings;
    settings.palette = data;
    store.SetSettings(settings);
    store.SaveNow();

    UserSettings loaded;
    assert(UserSettingsIO::Load((dir.path() + "/settings.bin").toStdString(), loaded));
    assert(loaded.palette == data);

    // Sem apendice (settings.bin antigo) as listas ficam vazias e o resto e lido.
    UserSettings plain;
    plain.coop_nick = "sem apendice";
    assert(UserSettingsIO::Save((dir.path() + "/plain.bin").toStdString(), plain));
    UserSettings from_plain;
    assert(UserSettingsIO::Load((dir.path() + "/plain.bin").toStdString(), from_plain));
    assert(from_plain.coop_nick == "sem apendice");
    assert(from_plain.palette.recent_colors.empty());
    assert(from_plain.palette.image_palette.empty());
}

void TestSwatchWidget() {
    std::cout << "[2] clique na amostra emite a cor..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    UserSettingsStore store;
    store.Initialize(dir.path());
    store.AddRecentColor(Color32(12, 200, 90, 255));

    ColorPaletteWidget widget(store);
    widget.Refresh();
    // As amostras antigas saem por deleteLater: processa as exclusões antes de contar.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const auto swatches = widget.findChildren<QToolButton*>();
    assert(swatches.size() == 1);
    bool picked = false;
    Color32 got;
    QObject::connect(&widget, &ColorPaletteWidget::colorPicked, &widget,
                     [&picked, &got](Color32 c) { picked = true; got = c; });
    swatches.front()->click();
    assert(picked);
    assert(got == Color32(12, 200, 90, 255));

    // Uso real: escolher a cor a põe na frente das recentes, e a grade é refeita DURANTE o clique
    // da amostra (ela é apagada no próprio `clicked`). Precisa sobreviver e reordenar.
    const Color32 second(200, 40, 10, 255);
    store.AddRecentColor(second);   // recentes: second, primeira
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QObject::connect(&widget, &ColorPaletteWidget::colorPicked, &store, &UserSettingsStore::AddRecentColor);
    QToolButton* older = nullptr;
    for (QToolButton* swatch : widget.findChildren<QToolButton*>()) {
        if (swatch->toolTip() == QStringLiteral("R12 G200 B90")) {
            older = swatch;
        }
    }
    assert(older != nullptr);
    older->click();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    assert(store.Settings().palette.recent_colors.front() == Color32(12, 200, 90, 255));
    assert(widget.findChildren<QToolButton*>().size() == 2);
}

// Conta-gotas com Alt arrastando: a cor ao vivo sai a cada movimento (colorPreviewed), mas só a cor
// final, ao soltar, sai como escolhida (colorPicked) — é ela que entra nas recentes.
void TestAltEyedropperDrag() {
    std::cout << "[3] conta-gotas com Alt: so a cor final vira recente..." << std::endl;
    const Color32 red(220, 30, 30, 255);
    const Color32 blue(20, 40, 220, 255);
    auto canvas = std::make_shared<Canvas>(200, 100, 300.0);
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 200; ++x) {
            canvas->ActiveLayer()->Grid().SetPixel(x, y, x < 100 ? red : blue);
        }
    }
    BrushEngine engine;
    Renderer renderer{1};
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(400, 200);
    widget.show();
    QApplication::processEvents();

    std::vector<Color32> previewed;
    std::vector<Color32> picked;
    QObject::connect(&widget, &CanvasWidget::colorPreviewed, &widget,
                     [&previewed](Color32 c) { previewed.push_back(c); });
    QObject::connect(&widget, &CanvasWidget::colorPicked, &widget,
                     [&picked](Color32 c) { picked.push_back(c); });

    const Vec2 center(widget.width() * 0.5, widget.height() * 0.5);
    const auto send = [&](QEvent::Type type, double x, Qt::MouseButtons buttons) {
        const Vec2 s = widget.CanvasToScreen(Vec2(x, 50), center);
        const QPointF p(s.x, s.y);
        QMouseEvent ev(type, p, p, Qt::LeftButton, buttons, Qt::AltModifier);
        QApplication::sendEvent(&widget, &ev);
    };
    send(QEvent::MouseButtonPress, 30, Qt::LeftButton);
    for (double x = 40; x <= 170; x += 10) {
        send(QEvent::MouseMove, x, Qt::LeftButton);
    }
    assert(picked.empty());                                    // arrastando: nada escolhido ainda
    assert(previewed.front() == red && previewed.back() == blue);
    send(QEvent::MouseButtonRelease, 170, Qt::NoButton);
    assert(picked.size() == 1 && picked.front() == blue);      // só a cor final
}

// A largura do viewport muda quando a barra vertical aparece. Se as colunas forem contadas por ela,
// encolher o painel oscila: menos colunas -> mais linhas -> barra -> menos colunas. A contagem tem de
// depender só da largura do scroll, com a barra sempre descontada.
std::vector<QPoint> SwatchPositions(const ColorPaletteWidget& widget) {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    std::vector<QPoint> out;
    for (const QToolButton* swatch : widget.findChildren<QToolButton*>()) {
        if (swatch->isVisible()) {
            out.emplace_back(swatch->x(), swatch->y());
        }
    }
    std::sort(out.begin(), out.end(), [](const QPoint& a, const QPoint& b) {
        return a.y() != b.y() ? a.y() < b.y() : a.x() < b.x();
    });
    return out;
}

void Settle() {
    for (int i = 0; i < 3; ++i) {
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

int ColumnsInFirstRow(const ColorPaletteWidget& widget) {
    const auto positions = SwatchPositions(widget);
    if (positions.empty()) {
        return 0;
    }
    const int first_row = positions.front().y();
    int columns = 0;
    for (const QPoint& at : positions) {
        if (at.y() != first_row) {
            break;
        }
        ++columns;
    }
    return columns;
}

void TestResizeNoOscillation() {
    std::cout << "[4] encolher o painel não oscila ao aparecer a barra vertical..." << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    UserSettingsStore store;
    store.Initialize(dir.path());
    UserSettings settings;
    for (int i = 0; i < 24; ++i) {
        settings.palette.recent_colors.emplace_back(static_cast<uint8_t>(i * 7), 90, 40, 255);
    }
    store.SetSettings(settings);

    ColorPaletteWidget widget(store);
    widget.resize(300, 140);   // altura pequena de propósito: 24 amostras pedem rolagem
    widget.show();
    Settle();
    auto* area = widget.findChild<QScrollArea*>();
    assert(area && area->verticalScrollBar());

    for (int w = 300; w >= 140; w -= 2) {
        widget.resize(w, 140);
        Settle();
        const auto before = SwatchPositions(widget);
        assert(!before.empty());
        for (int i = 0; i < 3; ++i) {
            Settle();   // nenhum evento posterior muda a grade sozinho
        }
        assert(SwatchPositions(widget) == before);
        for (const QPoint& at : before) {
            assert(at.x() + 20 <= area->viewport()->width() + 1);
        }
    }

    // Mesma largura, só muda a altura (e com ela a barra vertical): a grade não pode perder uma
    // coluna só porque o viewport ficou 15 px mais estreito. Era aqui que o painel pulsava.
    // A altura alta comporta também a seção de paletas nomeadas (F40d) e o botão de extrair.
    widget.resize(320, 600);
    Settle();
    assert(!area->verticalScrollBar()->isVisible());
    const int columns_without_bar = ColumnsInFirstRow(widget);
    assert(columns_without_bar > 1);

    widget.resize(320, 120);
    Settle();
    assert(area->verticalScrollBar()->isVisible());
    assert(ColumnsInFirstRow(widget) == columns_without_bar);
    widget.hide();
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestExtractionAndStorage();
    TestSwatchWidget();
    TestAltEyedropperDrag();
    TestResizeNoOscillation();
    std::cout << "[PASS] ColorPalette: all 4 checks passed." << std::endl;
    return 0;
}
