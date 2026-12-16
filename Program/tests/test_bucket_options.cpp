// F23a/F23b — balde: bloqueio de transparência e opções (tolerância, borda suave, expandir/contrair).
#include "../src/core/canvas/canvas.hpp"
#include "../src/io/user_settings_io.hpp"
#include "../src/tools/bucket_tool.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QSlider>

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unordered_map>
#include <vector>

using namespace Draw;

namespace {

const Color32 kInk(0, 0, 0, 255);
const Color32 kRed(220, 30, 30, 255);
const Color32 kPaper(250, 250, 250, 255);

// F23a: camada com transparência bloqueada. Metade esquerda papel opaco, direita vazia; o clique
// no vazio não pode criar pixels, e o clique no papel troca só a cor (alfa intacto).
void TestLockTransparency() {
    std::cout << "[Teste 1] Bloqueio de transparencia\n";
    Canvas canvas(64, 32, 300.0);
    Layer* layer = canvas.ActiveLayer();
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            layer->Grid().SetPixel(x, y, Color32(250, 250, 250, x < 16 ? 255 : 128));
        }
    }
    layer->SetLockTransparency(true);

    std::unordered_map<uint64_t, TilePtr> old_tiles;
    const RectI empty_click = BucketTool::Fill(canvas, 48, 10, kRed, 0, &old_tiles);
    assert(empty_click.IsEmpty());
    for (int x = 32; x < 64; ++x) {
        assert(layer->Grid().GetPixel(x, 10) == Color32::Transparent());
    }

    BucketTool::Fill(canvas, 4, 4, kRed, 0, &old_tiles);
    const Color32 opaque = layer->Grid().GetPixel(4, 4);
    assert(opaque == kRed);
    assert(layer->Grid().GetPixel(20, 4) == Color32(250, 250, 250, 128));   // fora da tolerância 0
    BucketTool::Fill(canvas, 20, 4, kRed, 0, &old_tiles);
    assert(layer->Grid().GetPixel(20, 4) == Color32(220, 30, 30, 128));
    assert(layer->Grid().GetPixel(48, 10) == Color32::Transparent());
}

// Anel preto grosso em volta de um vão transparente [x0, x1) × [y0, y1); o resto do canvas vazio.
Canvas MakeWell(int x0, int y0, int x1, int y1) {
    Canvas canvas(64, 64, 300.0);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const bool hole = (x >= x0 && x < x1 && y >= y0 && y < y1);
            const bool ring = (x >= x0 - 6 && x < x1 + 6 && y >= y0 - 6 && y < y1 + 6);
            if (ring && !hole) {
                canvas.ActiveLayer()->Grid().SetPixel(x, y, kInk);
            }
        }
    }
    return canvas;
}

bool IsRed(Canvas& canvas, int x, int y) {
    return canvas.ActiveLayer()->Grid().GetPixel(x, y) == kRed;
}

void TestTolerance() {
    std::cout << "[Teste 2] Tolerancia\n";
    for (int tolerance : {0, 40}) {
        Canvas canvas(64, 8, 300.0);
        for (int x = 0; x < 64; ++x) {
            for (int y = 0; y < 8; ++y) {
                canvas.ActiveLayer()->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x * 2), 100, 100, 255));
            }
        }
        BucketSettings options;
        options.tolerance = tolerance;
        BucketTool::Fill(canvas, 0, 0, kRed, options);
        int filled = 0;
        for (int x = 0; x < 64; ++x) {
            filled += IsRed(canvas, x, 4) ? 1 : 0;
        }
        // Diferença = (2x)/4 em inteiro: tolerância 0 aceita x ≤ 1 (comportamento de sempre);
        // 40 alcança x = 81, ou seja, a linha toda.
        assert(filled == (tolerance == 0 ? 2 : 64));
    }
}

void TestExpandContract() {
    std::cout << "[Teste 3] Expandir e contrair\n";
    BucketSettings grow;
    grow.expand_px = 2;
    Canvas expanded = MakeWell(20, 20, 30, 30);
    BucketTool::Fill(expanded, 25, 25, kRed, grow);
    assert(IsRed(expanded, 18, 25) && !IsRed(expanded, 17, 25));   // 2 px para fora, por baixo da linha
    assert(IsRed(expanded, 19, 19) && !IsRed(expanded, 18, 18));   // canto: disco, não quadrado
    assert(expanded.ActiveLayer()->Grid().GetPixel(17, 25) == kInk);

    BucketSettings shrink;
    shrink.expand_px = -2;
    Canvas contracted = MakeWell(20, 20, 40, 40);
    BucketTool::Fill(contracted, 30, 30, kRed, shrink);
    assert(!IsRed(contracted, 21, 30) && IsRed(contracted, 22, 30));
    assert(contracted.ActiveLayer()->Grid().GetPixel(21, 30) == Color32::Transparent());

    // A borda do canvas não é borda da região: contrair num canvas vazio pinta tudo.
    Canvas blank(32, 32, 300.0);
    BucketTool::Fill(blank, 5, 5, kRed, shrink);
    assert(IsRed(blank, 0, 0) && IsRed(blank, 31, 31));
}

void TestAntialias() {
    std::cout << "[Teste 4] Borda suave (e com transparencia bloqueada)\n";
    Canvas canvas(40, 20, 300.0);
    for (int y = 0; y < 20; ++y) {
        canvas.ActiveLayer()->Grid().SetPixel(20, y, kInk);
    }
    BucketSettings options;
    options.antialias = true;
    BucketTool::Fill(canvas, 5, 10, kRed, options);
    const Color32 edge = canvas.ActiveLayer()->Grid().GetPixel(20, 10);
    // 3 vizinhos de 9: 1/3 de vermelho sobre o preto.
    assert(edge.a == 255 && edge.r > 60 && edge.r < 85 && edge.g < 15 && edge.b < 15);
    assert(IsRed(canvas, 19, 10));
    assert(canvas.ActiveLayer()->Grid().GetPixel(21, 10) == Color32::Transparent());

    Canvas locked(40, 20, 300.0);
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 40; ++x) {
            locked.ActiveLayer()->Grid().SetPixel(x, y, x == 20 ? kInk : Color32(250, 250, 250, 90));
        }
    }
    locked.ActiveLayer()->SetLockTransparency(true);
    BucketTool::Fill(locked, 5, 10, kRed, options);
    assert(locked.ActiveLayer()->Grid().GetPixel(5, 10) == Color32(220, 30, 30, 90));
    assert(locked.ActiveLayer()->Grid().GetPixel(20, 10).a == 255);
}

std::vector<char> ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void TestSettingsRoundTrip() {
    std::cout << "[Teste 5] Opcoes no settings.bin (apendice depois do de atalhos)\n";
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "draw_test_bucket_options";
    std::filesystem::create_directories(dir);
    const std::string plain = (dir / "plain.bin").string();
    const std::string custom = (dir / "custom.bin").string();

    UserSettings base;
    base.shortcut_overrides.push_back({"tool.pen", {"Ctrl+1", "", ""}});
    // Padrão de fábrica: o balde fica na camada atual; a varinha nasce nas visíveis.
    assert(base.bucket.source == BucketSource::CurrentLayer);
    assert(base.wand.source == BucketSource::AllVisible);
    assert(UserSettingsIO::Save(plain, base));

    UserSettings changed = base;
    changed.bucket.tolerance = 80;
    changed.bucket.expand_px = -3;
    changed.bucket.antialias = true;
    changed.bucket.source = BucketSource::AllVisible;
    changed.bucket.gap_close_px = 12;
    changed.bucket.gesture = BucketGesture::Drag;
    assert(UserSettingsIO::Save(custom, changed));

    UserSettings loaded;
    assert(UserSettingsIO::Load(custom, loaded));
    assert(loaded.bucket == changed.bucket && loaded.shortcut_overrides == base.shortcut_overrides);

    // F23f: varinha sozinha (balde no padrão) e os dois juntos.
    UserSettings wand_only = base;
    wand_only.wand.tolerance = 33;
    assert(UserSettingsIO::Save(custom, wand_only));
    UserSettings wand_loaded;
    assert(UserSettingsIO::Load(custom, wand_loaded));
    assert(wand_loaded.wand == wand_only.wand && wand_loaded.bucket == BucketSettings{});
    UserSettings both = changed;
    both.wand.gap_close_px = 4;
    assert(UserSettingsIO::Save(custom, both));
    UserSettings both_loaded;
    assert(UserSettingsIO::Load(custom, both_loaded));
    assert(both_loaded.wand == both.wand && both_loaded.bucket == both.bucket);
    assert(UserSettingsIO::Save(custom, changed));

    // Padrão = nenhum apêndice: o arquivo é o mesmo de antes das opções.
    const std::vector<char> plain_bytes = ReadAll(plain);
    const std::vector<char> custom_bytes = ReadAll(custom);
    assert(custom_bytes.size() > plain_bytes.size());
    assert(std::equal(plain_bytes.begin(), plain_bytes.end(), custom_bytes.begin()));

    // Apêndice corrompido: só o balde volta ao padrão.
    std::vector<char> broken = custom_bytes;
    broken[broken.size() - 6] ^= 0x5A;
    std::ofstream(custom, std::ios::binary | std::ios::trunc).write(broken.data(), static_cast<std::streamsize>(broken.size()));
    UserSettings recovered;
    assert(UserSettingsIO::Load(custom, recovered));
    assert(recovered.bucket == BucketSettings{} && recovered.shortcut_overrides == base.shortcut_overrides);

    // Escolher "camada atual" na varinha é diferente do padrão e precisa sobreviver ao arquivo.
    UserSettings current_wand = base;
    current_wand.wand.source = BucketSource::CurrentLayer;
    assert(UserSettingsIO::Save(custom, current_wand));
    UserSettings current_loaded;
    assert(UserSettingsIO::Load(custom, current_loaded));
    assert(current_loaded.wand.source == BucketSource::CurrentLayer);

    // Fora da faixa entra na faixa.
    UserSettings wild;
    wild.bucket.tolerance = 999;
    wild.bucket.expand_px = -99;
    wild.bucket.gap_close_px = 999;
    UserSettingsIO::Sanitize(wild);
    assert(wild.bucket.tolerance == kMaxBucketTolerance && wild.bucket.expand_px == -kMaxBucketExpandPx);
    assert(wild.bucket.gap_close_px == kMaxBucketGapPx);
    std::filesystem::remove_all(dir);
}

// Painel: SetBucketOptions mostra sem emitir; mexer no controle emite; a seção só aparece no balde.
void TestPanel() {
    std::cout << "[Teste 6] Painel da ferramenta\n";
    ToolPanelWidget panel;
    int emitted = 0;
    BucketSettings last;
    QObject::connect(&panel, &ToolPanelWidget::bucketOptionsChanged, [&](const BucketSettings& options) {
        ++emitted;
        last = options;
    });
    BucketSettings saved;
    saved.tolerance = 42;
    saved.expand_px = -2;
    saved.antialias = true;
    saved.source = BucketSource::ReferenceLayers;
    saved.gap_close_px = 5;
    saved.gesture = BucketGesture::Lasso;
    panel.SetBucketOptions(saved);
    assert(emitted == 0);

    QCheckBox* antialias = nullptr;
    for (QCheckBox* box : panel.findChildren<QCheckBox*>()) {
        if (box->text() == "Borda suave") {
            antialias = box;
        }
    }
    assert(antialias && antialias->isChecked());
    antialias->setChecked(false);
    assert(emitted == 1 && last.tolerance == 42 && last.expand_px == -2 && !last.antialias);
    assert(last.source == BucketSource::ReferenceLayers);   // F23c: a origem volta do painel
    assert(last.gap_close_px == 5);                         // F23d
    assert(last.gesture == BucketGesture::Lasso);           // F23e

    panel.show();
    panel.SelectTool(ToolId::Bucket);
    assert(antialias->isVisibleTo(&panel));

    // F23f: a mesma seção na varinha, com os valores dela e sem borda suave.
    // Antes de qualquer opção salva, a varinha nasce em "todas as visíveis".
    panel.SelectTool(ToolId::SelectWand);
    QComboBox* source = nullptr;
    for (QComboBox* combo : panel.findChildren<QComboBox*>()) {
        if (combo->count() == 3 && combo->itemText(0) == "Camada atual") {
            source = combo;
        }
    }
    assert(source && source->currentData().toInt() == static_cast<int>(BucketSource::AllVisible));

    BucketSettings wand;
    wand.tolerance = 7;
    wand.gap_close_px = 3;
    panel.SetWandOptions(wand);
    assert(source->currentData().toInt() == static_cast<int>(BucketSource::CurrentLayer));
    int wand_emitted = 0;
    BucketSettings wand_last;
    QObject::connect(&panel, &ToolPanelWidget::wandOptionsChanged, [&](const BucketSettings& options) {
        ++wand_emitted;
        wand_last = options;
    });
    panel.SelectTool(ToolId::SelectWand);
    QSlider* tolerance = nullptr;
    for (QSlider* slider : panel.findChildren<QSlider*>()) {
        if (slider->isVisibleTo(&panel) && slider->maximum() == kMaxBucketTolerance) {
            tolerance = slider;
        }
    }
    assert(tolerance && tolerance->value() == 7);
    assert(!antialias->isVisibleTo(&panel));
    const int bucket_emitted = emitted;
    tolerance->setValue(9);
    assert(wand_emitted == 1 && wand_last.tolerance == 9 && wand_last.gap_close_px == 3);
    assert(emitted == bucket_emitted);   // o balde não mudou
    // "Todas as visíveis" volta a ser escolhível no painel da varinha.
    source->setCurrentIndex(source->findData(static_cast<int>(BucketSource::AllVisible)));
    assert(wand_emitted == 2 && wand_last.source == BucketSource::AllVisible && wand_last.tolerance == 9);
    assert(emitted == bucket_emitted);

    panel.SelectTool(ToolId::Bucket);
    assert(tolerance->value() == 42 && antialias->isVisibleTo(&panel));
    panel.SelectTool(ToolId::Pen);
    assert(!antialias->isVisibleTo(&panel));
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestLockTransparency();
    TestTolerance();
    TestExpandContract();
    TestAntialias();
    TestSettingsRoundTrip();
    TestPanel();
    std::cout << "OK\n";
    return 0;
}
