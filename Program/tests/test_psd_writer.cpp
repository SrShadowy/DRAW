// Gravador de PSD: ida e volta pelo leitor do DRAW (estrutura, pixels, máscaras), a imagem achatada
// gravada contra a composição do canvas, o PackBits contra o decodificador e o que o PSD não guarda.
#include "../src/core/layers/layer_tree.hpp"
#include "../src/io/big_endian_cursor.hpp"
#include "../src/io/file_manager.hpp"
#include "../src/io/psd_channel_decoder.hpp"
#include "../src/io/psd_format.hpp"
#include "../src/io/psd_layer_parser.hpp"
#include "../src/io/psd_layer_record_writer.hpp"
#include "../src/io/psd_layer_writer.hpp"
#include "../src/io/psd_reader.hpp"
#include "../src/io/psd_writer.hpp"
#include "../src/render/renderer.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int32_t kWidth = 300;    // passa da borda do primeiro ladrilho (256)
constexpr int32_t kHeight = 200;
constexpr double kDpi = 144;
constexpr float kOpacityTolerance = 1.0f / 255.0f;
const char* const kUnicodeName = "Sombra ção 🎨";

std::filesystem::path TempPath(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

void FillRect(SparseGrid& grid, const RectI& rect, Color32 color) {
    for (int32_t y = rect.y0; y < rect.y1; ++y) {
        for (int32_t x = rect.x0; x < rect.x1; ++x) {
            grid.SetPixel(x, y, color);
        }
    }
}

// Pixels com cor variando (para o PackBits ter literais e corridas).
void FillGradient(SparseGrid& grid, const RectI& rect) {
    for (int32_t y = rect.y0; y < rect.y1; ++y) {
        for (int32_t x = rect.x0; x < rect.x1; ++x) {
            const auto v = static_cast<uint8_t>((x * 7 + y * 3) & 0xFF);
            grid.SetPixel(x, y, Color32(v, static_cast<uint8_t>(255 - v), static_cast<uint8_t>(x & 0x0F), 255));
        }
    }
}

LayerPtr AddChild(Canvas& canvas, const std::string& name, LayerType type, int parent_id) {
    LayerPtr layer = canvas.AddLayer(name, type);
    layer->SetParentFolderId(parent_id);
    return layer;
}

// Fundo, pasta fechada a 50% com uma camada Sombra (nome Unicode), uma pasta oculta aninhada com
// uma camada recortada em Luz linear e uma oculta; por cima, camada com máscara, uma Binário e uma vazia.
Canvas BuildDocument() {
    Canvas canvas(kWidth, kHeight, kDpi);
    canvas.ClearLayers();
    LayerPtr base = canvas.AddLayer("Fundo");
    FillRect(base->Grid(), RectI(0, 0, kWidth, kHeight), Color32(10, 20, 30, 255));
    base->SetLockTransparency(true);

    LayerPtr outer = std::make_shared<Layer>("Pasta externa", LayerType::Folder);
    outer->SetId(canvas.NextLayerId());
    LayerPtr inner = std::make_shared<Layer>("Interna", LayerType::Folder);
    inner->SetId(canvas.NextLayerId());

    LayerPtr shade = AddChild(canvas, kUnicodeName, LayerType::Raster, outer->Id());
    FillGradient(shade->Grid(), RectI(240, 10, 290, 60));
    shade->SetBlendMode(BlendMode::Shade);
    shade->SetOpacity(0.4f);
    LayerPtr clipped = AddChild(canvas, "Recortada", LayerType::Raster, inner->Id());
    FillRect(clipped->Grid(), RectI(20, 20, 40, 40), Color32(200, 180, 90, 128));
    clipped->SetClippingGroup(true);
    clipped->SetBlendMode(BlendMode::LinearLight);
    clipped->SetOpacity(0.7f);
    inner->SetParentFolderId(outer->Id());
    inner->SetVisible(false);
    canvas.InsertLayer(canvas.LayerCount(), inner);
    LayerPtr hidden = AddChild(canvas, "Oculta", LayerType::Raster, outer->Id());
    FillRect(hidden->Grid(), RectI(5, 5, 15, 15), Color32(1, 2, 3, 255));
    hidden->SetVisible(false);
    outer->SetOpacity(0.5f);
    outer->SetCollapsed(true);
    canvas.InsertLayer(canvas.LayerCount(), outer);

    LayerPtr masked = canvas.AddLayer("Mascarada");
    FillRect(masked->Grid(), RectI(0, 0, 100, 100), Color32(200, 0, 0, 255));
    masked->EnableMask(true);
    FillRect(masked->MaskGrid(), RectI(0, 0, 50, 100), Color32(0, 0, 0, 255));
    FillRect(masked->MaskGrid(), RectI(60, 0, 70, 100), Color32(0, 0, 0, 128));
    LayerPtr mask_off = canvas.AddLayer("Mascara desativada");
    FillRect(mask_off->Grid(), RectI(140, 0, 150, 10), Color32(0, 90, 0, 255));
    mask_off->EnableMask(true);
    mask_off->SetMaskActive(false);
    FillRect(mask_off->MaskGrid(), RectI(140, 0, 145, 10), Color32(0, 0, 0, 255));
    LayerPtr binary = canvas.AddLayer("Binaria");
    FillRect(binary->Grid(), RectI(120, 120, 130, 130), Color32(90, 90, 90, 255));
    binary->SetBlendMode(BlendMode::BinaryThreshold);
    canvas.AddLayer("Vazia");
    return canvas;
}

// Hash da grade dentro do canvas, ladrilho a ladrilho; pixel de alfa 0 conta como zero.
uint64_t GridHash(const SparseGrid& grid) {
    uint64_t h = 1469598103934665603ULL;
    for (int32_t ty = 0; ty * Tile::SIZE < kHeight; ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < kWidth; ++tx) {
            const Tile* tile = grid.GetTile(tx, ty);
            if (!tile) continue;
            const int32_t cols = std::min(Tile::SIZE, kWidth - tx * Tile::SIZE);
            const int32_t rows = std::min(Tile::SIZE, kHeight - ty * Tile::SIZE);
            for (int32_t y = 0; y < rows; ++y) {
                for (int32_t x = 0; x < cols; ++x) {
                    const Color32 c = tile->Data()[static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x)];
                    if (c.a == 0) continue;
                    const uint64_t pos = (static_cast<uint64_t>(ty * Tile::SIZE + y) << 32) | static_cast<uint32_t>(tx * Tile::SIZE + x);
                    h = (h ^ pos) * 1099511628211ULL;
                    h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) * 1099511628211ULL;
                }
            }
        }
    }
    return h;
}

std::string ParentName(const Canvas& canvas, const Layer& layer) {
    const Layer* parent = canvas.FindLayerById(layer.ParentFolderId());
    return parent ? parent->Name() : "";
}

// As quatro combinações que o gravador faz.
constexpr PsdWriteOptions kEveryKind[] = {
    {PsdVariant::Psd, false}, {PsdVariant::Psd, true}, {PsdVariant::Psb, false}, {PsdVariant::Psb, true},
};

void TestRoundTrip(const PsdWriteOptions& options) {
    const Canvas original = BuildDocument();
    const std::filesystem::path path = TempPath("draw_test_psd_writer.psd");
    assert(PsdWriter::SaveToFile(path.string(), original, options) == Status::Success);
    Canvas reopened;
    assert(PsdReader::LoadFromFile(path.string(), reopened) == Status::Success);

    assert(reopened.Width() == kWidth && reopened.Height() == kHeight);
    assert(std::abs(reopened.DPI() - kDpi) < 0.01);
    assert(reopened.LayerCount() == original.LayerCount());
    for (size_t i = 0; i < original.LayerCount(); ++i) {
        const Layer& a = *original.GetLayer(i);
        const Layer& b = *reopened.GetLayer(i);
        assert(a.Name() == b.Name());
        assert(a.Type() == b.Type());
        const BlendMode expected_mode = (a.Mode() == BlendMode::BinaryThreshold) ? BlendMode::Normal : a.Mode();
        assert(a.Type() == LayerType::Folder || b.Mode() == expected_mode);
        assert(std::abs(a.Opacity() - b.Opacity()) <= kOpacityTolerance);
        assert(a.IsVisible() == b.IsVisible());
        assert(a.IsClippingGroup() == b.IsClippingGroup());
        assert(a.IsLockTransparency() == b.IsLockTransparency());
        assert(a.Type() != LayerType::Folder || a.IsCollapsed() == b.IsCollapsed());
        assert(ParentName(original, a) == ParentName(reopened, b));
        assert(a.HasMask() == b.HasMask() && a.IsMaskActive() == b.IsMaskActive());
        assert(GridHash(a.Grid()) == GridHash(b.Grid()));
        assert(!a.HasMask() || GridHash(a.MaskGrid()) == GridHash(b.MaskGrid()));
    }
    std::filesystem::remove(path);
    std::cout << "Teste 1: ida e volta (pastas aninhadas, máscara, nome Unicode, modos, opacidade). OK" << std::endl;
}

std::vector<uint8_t> ReadAll(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A imagem achatada gravada é a composição do canvas (as camadas visíveis, sem o papel).
// Todo modo do DRAW volta igual pela chave do PSD, menos o Binário, que não existe lá.
void TestEveryBlendModeHasKey() {
    for (int i = 0; i <= static_cast<int>(kLastBlendMode); ++i) {
        const BlendMode mode = static_cast<BlendMode>(i);
        const BlendMode expected = mode == BlendMode::BinaryThreshold ? BlendMode::Normal : mode;
        assert(MapPsdBlendMode(PsdBlendKey(mode)) == expected);
    }
}

void TestMergedImageMatchesComposite(const PsdWriteOptions& options) {
    const Canvas canvas = BuildDocument();
    const std::filesystem::path path = TempPath("draw_test_psd_writer_merged.psd");
    assert(PsdWriter::SaveToFile(path.string(), canvas, options) == Status::Success);
    const std::vector<uint8_t> bytes = ReadAll(path);
    std::filesystem::remove(path);

    BigEndianCursor cursor(bytes.data(), bytes.size());
    assert(cursor.Skip(kPsdHeaderBytes));
    for (int section = 0; section < 2; ++section) {   // modo de cor e recursos
        uint32_t len = 0;
        assert(cursor.U32(len) && cursor.Skip(len));
    }
    uint64_t layers = 0;
    assert(ReadPsdLength(cursor, options.variant, layers) && cursor.Skip(layers));
    std::vector<std::vector<uint8_t>> merged;
    const uint16_t depth = options.sixteen_bits ? kPsdDepth16 : kPsdDepth8;
    assert(DecodePsdMergedChannels(cursor, kWidth, kHeight, 4, depth, merged, options.variant));
    assert(cursor.Remaining() == 0);
    assert(merged.size() == 4);

    std::vector<TileRef> scratch;
    std::vector<Color32> tile(Tile::PIXEL_COUNT);
    const LayerFilter visible = [&canvas](const Layer& l) { return IsLayerEffectivelyVisible(canvas, l); };
    for (int32_t ty = 0; ty * Tile::SIZE < kHeight; ++ty) {
        for (int32_t tx = 0; tx * Tile::SIZE < kWidth; ++tx) {
            std::fill(tile.begin(), tile.end(), Color32::Transparent());
            Renderer::ComposeTileStraight(canvas, tx, ty, visible, scratch, tile.data());
            for (int32_t y = 0; y < Tile::SIZE && ty * Tile::SIZE + y < kHeight; ++y) {
                for (int32_t x = 0; x < Tile::SIZE && tx * Tile::SIZE + x < kWidth; ++x) {
                    const Color32 c = tile[static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x)];
                    const size_t i = static_cast<size_t>(ty * Tile::SIZE + y) * kWidth + static_cast<size_t>(tx * Tile::SIZE + x);
                    assert(merged[0][i] == c.r && merged[1][i] == c.g && merged[2][i] == c.b && merged[3][i] == c.a);
                }
            }
        }
    }
    std::cout << "Teste 2: imagem achatada igual à composição do canvas. OK" << std::endl;
}

// PackBits: corridas de todos os tamanhos (1 a 300), literais e bordas de 128, contra o decodificador.
void TestPackBitsMatchesDecoder() {
    std::vector<uint8_t> row;
    uint32_t state = 12345;
    for (int run = 1; run <= 300; run += 7) {
        state = state * 1664525u + 1013904223u;
        row.insert(row.end(), static_cast<size_t>(run), static_cast<uint8_t>(state >> 24));
        for (int k = 0; k < run % 5; ++k) {
            state = state * 1664525u + 1013904223u;
            row.push_back(static_cast<uint8_t>(state >> 24));
        }
    }
    for (size_t len : {size_t{1}, size_t{2}, size_t{3}, size_t{127}, size_t{128}, size_t{129}, row.size()}) {
        std::vector<uint8_t> encoded;
        PackBitsEncodeRow(row.data(), len, encoded);
        std::vector<uint8_t> decoded(len);
        BigEndianCursor cursor(encoded.data(), encoded.size());
        assert(DecodePackBitsRow(cursor, decoded.data(), len));
        assert(cursor.Remaining() == 0);
        assert(std::equal(decoded.begin(), decoded.end(), row.begin()));
    }
    std::cout << "Teste 3: PackBits ida e volta. OK" << std::endl;
}

// O que o PSD não guarda vira aviso; canvas acima de 30000 px é recusado; formato só de leitura
// não recebe .draw com o nome dele.
void TestCompatibilityAndRefusals() {
    Canvas plain(kWidth, kHeight, kDpi);
    plain.SetPaperColor(Color32(255, 255, 255, 255));
    assert(PsdWriter::CheckCompatibility(plain).is_fully_representable);

    const Canvas doc = BuildDocument();
    const PsdCompatibilityReport report = PsdWriter::CheckCompatibility(doc);
    assert(!report.is_fully_representable && !report.too_large);
    assert(!report.warnings.empty());

    Canvas tinted(kWidth, kHeight, kDpi);
    tinted.SetPaperColor(Color32(240, 230, 200, 255));
    assert(!PsdWriter::CheckCompatibility(tinted).is_fully_representable);

    Canvas huge(static_cast<int32_t>(kPsdMaxDimensionPx) + 1, 1, kDpi);
    assert(PsdWriter::CheckCompatibility(huge).too_large);
    assert(!PsdWriter::CheckCompatibility(huge, PsdVariant::Psb).too_large);
    const std::filesystem::path huge_path = TempPath("draw_test_psd_writer_huge.psd");
    assert(PsdWriter::SaveToFile(huge_path.string(), huge) == Status::UnsupportedVersion);
    assert(!std::filesystem::exists(huge_path));

    // O mesmo canvas cabe no PSB, com tinta no último pixel.
    huge.GetLayer(0)->Grid().SetPixel(huge.Width() - 1, 0, Color32(7, 8, 9, 255));
    FileManager files;
    const std::filesystem::path psb_path = TempPath("draw_test_psd_writer_huge.psb");
    assert(FileManager::CanSaveDocumentTo(psb_path.string()));
    assert(files.SaveDocument(psb_path.string(), huge) == Status::Success);
    Canvas wide;
    assert(files.OpenDocument(psb_path.string(), wide) == Status::Success);
    assert(wide.Width() == huge.Width() && wide.GetLayer(0)->Grid().GetPixel(huge.Width() - 1, 0) == Color32(7, 8, 9, 255));
    std::filesystem::remove(psb_path);

    const std::filesystem::path kra_path = TempPath("draw_test_psd_writer.kra");
    assert(files.SaveDocument(kra_path.string(), plain) == Status::NotImplemented);
    assert(!std::filesystem::exists(kra_path));
    assert(FileManager::CanSaveDocumentTo("a.PSD") && FileManager::CanSaveDocumentTo("a.draw"));
    assert(FileManager::CanSaveDocumentTo("a.sai2") && FileManager::CanSaveDocumentTo("a.png"));
    assert(!FileManager::CanSaveDocumentTo("a.kra") && !FileManager::CanSaveDocumentTo("a.sai"));

    const std::filesystem::path psd_path = TempPath("draw_test_psd_writer_fm.psd");
    assert(files.SaveDocument(psd_path.string(), plain) == Status::Success);
    Canvas back;
    assert(files.OpenDocument(psd_path.string(), back) == Status::Success);
    assert(back.LayerCount() == plain.LayerCount());
    std::filesystem::remove(psd_path);
    std::cout << "Teste 4: avisos, recusa de canvas grande e de formato só de leitura. OK" << std::endl;
}

// O contorno (camada e pasta) vira o Traçado externo do Photoshop e volta; a Cor da Camada vai aplicada.
void TestBorderAndLayerColor() {
    Canvas canvas(kWidth, kHeight, kDpi);
    Layer& layer = *canvas.GetLayer(0);
    FillRect(layer.Grid(), RectI(40, 40, 80, 80), Color32(0, 0, 0, 255));
    FillRect(layer.Grid(), RectI(80, 40, 90, 80), Color32(255, 255, 255, 255));
    layer.SetLayerColorEnabled(true);
    layer.SetLayerColor(Color32(30, 90, 200, 255));
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(Color32(250, 10, 40, 255));
    border.SetWidthPx(7);
    border.SetOpacity(0.5);
    layer.SetBorder(border);
    LayerPtr folder = canvas.AddFolder("Grupo");
    BorderEffect soft = border;
    soft.SetWidthPx(3.4);
    soft.SetHardness(0);
    folder->SetBorder(soft);

    const PsdCompatibilityReport report = PsdWriter::CheckCompatibility(canvas);
    assert(report.warnings.size() == 2);   // a Cor da Camada e a borda suave da pasta; a dura vai exata
    for (const PsdWriteOptions& options : kEveryKind) {
        const std::filesystem::path path = TempPath("draw_test_psd_border.psd");
        assert(PsdWriter::SaveToFile(path.string(), canvas, options) == Status::Success);
        Canvas back;
        DrawLoadReport opened;
        assert(PsdReader::LoadFromFile(path.string(), back, &opened) == Status::Success);
        std::filesystem::remove(path);
        assert(opened.unsupported_items.empty() && opened.damaged_items.empty());
        const Layer& read = *back.GetLayer(0);
        assert(read.Border() == border);
        assert(!read.HasLayerColor());
        for (const int32_t x : {50, 85}) {
            assert(read.Grid().GetPixel(x, 50) ==
                   ApplyLayerColor(layer.Grid().GetPixel(x, 50), layer.LayerColor(), layer.SubColor()));
        }
        assert(back.GetLayer(1)->Type() == LayerType::Folder);
        assert(back.GetLayer(1)->Border().WidthPx() == 3 && back.GetLayer(1)->Border().Hardness() == 1);
    }
    std::cout << "Teste 5: contorno ida e volta; Cor da Camada aplicada nos pixels. OK" << std::endl;
}

// Cortado em qualquer ponto, ou com um byte trocado, o arquivo abre o que der ou é recusado: nunca cai.
void TestDamagedFilesNeverCrash() {
    Canvas canvas(24, 16, kDpi);
    FillRect(canvas.GetLayer(0)->Grid(), RectI(2, 2, 20, 12), Color32(9, 90, 190, 255));
    BorderEffect border;
    border.SetEnabled(true);
    canvas.GetLayer(0)->SetBorder(border);
    const std::filesystem::path path = TempPath("draw_test_psd_damaged.psb");
    const auto open = [&path](const std::vector<uint8_t>& bytes) {
        {
            std::ofstream out(path, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        Canvas back;
        FileManager files;
        return files.OpenDocument(path.string(), back);
    };
    for (const PsdWriteOptions& options : {kEveryKind[2], kEveryKind[3]}) {
        assert(PsdWriter::SaveToFile(path.string(), canvas, options) == Status::Success);
        const std::vector<uint8_t> whole = ReadAll(path);
        for (size_t size = 0; size < whole.size(); size += 3) {
            (void)open(std::vector<uint8_t>(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)));
        }
        for (size_t at = kPsdHeaderBytes; at < whole.size(); at += 2) {
            std::vector<uint8_t> changed = whole;
            changed[at] ^= 0xFF;
            (void)open(changed);
        }
        assert(IsOk(open(whole)));
    }
    std::filesystem::remove(path);
    std::cout << "Teste 6: PSB cortado ou com byte trocado não derruba o leitor. OK" << std::endl;
}

} // namespace

int main(int, char**) {
    for (const PsdWriteOptions& options : kEveryKind) {
        TestRoundTrip(options);
        TestMergedImageMatchesComposite(options);
    }
    TestEveryBlendModeHasKey();
    TestBorderAndLayerColor();
    TestDamagedFilesNeverCrash();
    TestPackBitsMatchesDecoder();
    TestCompatibilityAndRefusals();
    std::cout << "PsdWriter: todos os testes passaram." << std::endl;
    return 0;
}
