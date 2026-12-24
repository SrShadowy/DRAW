// F14/C0 (3): DrawIO em memoria — snapshot de entrada na sala do Draw Coop.
// Contrato: SaveToBuffer gera os MESMOS bytes que Save(); LoadFromBuffer reconstroi o mesmo canvas;
// e a entrada de LoadFromBuffer e NAO confiavel (vem da rede): truncada ou corrompida, nunca derruba.

#include "linework_io_fixture.hpp"

#include "../src/io/draw_format.hpp"

#include <cstddef>
#include <cstring>

using namespace Draw;
using namespace LineworkIoFixture;

namespace {

constexpr int kCorruptionRounds = 400;
// Todos os prefixos ate aqui (cabecalhos de arquivo/camada/tile) e depois amostragem com passo primo.
constexpr size_t kDenseTruncationBytes = 4096;
constexpr size_t kTruncationStride = 257;
constexpr uint32_t kCorruptionSeed = 20261201u;

Canvas BuildFullCanvas() {
    Canvas canvas = BuildCanvas();
    Layer* extra = canvas.AddLayer("Sombra", LayerType::Raster).get();
    extra->SetOpacity(0.5f);
    extra->SetBlendMode(BlendMode::Multiply);
    extra->SetVisible(false);
    extra->SetClippingGroup(true);
    extra->SetLockTransparency(true);
    extra->EnableMask(true);
    for (int y = 100; y < 380; ++y) {
        for (int x = 200; x < 500; ++x) {
            extra->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y), 90, 200));
            extra->MaskGrid().SetPixel(x, y, Color32(0, 0, 0, static_cast<uint8_t>(x ^ y)));
        }
    }
    return canvas;
}

void AssertSameCanvas(const Canvas& a, const Canvas& b) {
    assert(a.Width() == b.Width() && a.Height() == b.Height());
    assert(a.LayerCount() == b.LayerCount());
    assert(a.ActiveLayerIndex() == b.ActiveLayerIndex());
    assert(a.PaperColor() == b.PaperColor());
    for (size_t i = 0; i < a.LayerCount(); ++i) {
        const Layer* la = a.GetLayer(i);
        const Layer* lb = b.GetLayer(i);
        assert(la && lb);
        assert(la->Id() == lb->Id() && la->Type() == lb->Type() && la->Name() == lb->Name());
        assert(la->Opacity() == lb->Opacity() && la->Mode() == lb->Mode());
        assert(la->IsVisible() == lb->IsVisible() && la->HasMask() == lb->HasMask());
        assert(SameGrid(la->Grid(), lb->Grid()));
        assert(SameGrid(la->MaskGrid(), lb->MaskGrid()));
        if (la->IsLinework()) {
            assert(la->Linework() && lb->Linework() && SameModel(*la->Linework(), *lb->Linework()));
        }
    }
}

} // namespace

static void TestBufferMatchesFileBytes() {
    std::cout << "[Teste 1] SaveToBuffer gera os mesmos bytes que Save()..." << std::endl;
    const Canvas src = BuildFullCanvas();
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    std::vector<uint8_t> buffer;
    assert(IsOk(DrawIO::SaveToBuffer(src, buffer)));
    const std::vector<uint8_t> file_bytes = ReadFile(kPathA);
    std::cout << "  " << buffer.size() << " bytes" << std::endl;
    assert(!buffer.empty());
    assert(buffer == file_bytes);
}

static void TestRoundTripFromBuffer() {
    std::cout << "[Teste 2] LoadFromBuffer reconstroi o canvas (camadas, mascara, Linework, imagem)..." << std::endl;
    const Canvas src = BuildFullCanvas();
    std::vector<uint8_t> buffer;
    assert(IsOk(DrawIO::SaveToBuffer(src, buffer)));

    Canvas dst(1, 1);
    assert(IsOk(DrawIO::LoadFromBuffer(buffer.data(), buffer.size(), dst)));
    AssertSameCanvas(src, dst);
    assert(ImageExporter::RenderToRgba(dst).rgba8888 == ImageExporter::RenderToRgba(src).rgba8888);

    // Idempotente: o canvas reconstruido serializa nos mesmos bytes.
    std::vector<uint8_t> again;
    assert(IsOk(DrawIO::SaveToBuffer(dst, again)));
    assert(again == buffer);

    // Arquivo e buffer chegam ao mesmo canvas.
    std::remove(kPathA.c_str());
    WriteBytes(kPathA, buffer);
    Canvas from_file(1, 1);
    assert(IsOk(DrawIO::Load(kPathA, from_file)));
    AssertSameCanvas(from_file, dst);
}

static void TestInvalidArguments() {
    std::cout << "[Teste 3] Buffer vazio ou ponteiro nulo sao recusados..." << std::endl;
    Canvas dst(1, 1);
    assert(!IsOk(DrawIO::LoadFromBuffer(nullptr, 0, dst)));
    assert(DrawIO::LoadFromBuffer(nullptr, 16, dst) == Status::InvalidParam);
}

static void TestTruncatedBuffersAreRejected() {
    std::cout << "[Teste 4] Toda truncagem e recusada sem travar..." << std::endl;
    const Canvas src = BuildFullCanvas();
    std::vector<uint8_t> buffer;
    assert(IsOk(DrawIO::SaveToBuffer(src, buffer)));
    // Cortar EXATAMENTE o apendice Linework produz um .draw v1 valido (compatibilidade da F8d).
    const size_t without_appendix = buffer.size() - AppendixSize(src);

    std::vector<size_t> lengths;
    for (size_t len = 0; len < buffer.size(); len += (len < kDenseTruncationBytes) ? 1 : kTruncationStride) {
        lengths.push_back(len);
    }
    for (size_t len : {without_appendix - 1, without_appendix, without_appendix + 1, buffer.size() - 1}) {
        lengths.push_back(len);
    }

    size_t accepted = 0;
    for (size_t len : lengths) {
        Canvas dst(1, 1);
        const Status status = DrawIO::LoadFromBuffer(buffer.data(), len, dst);
        if (IsOk(status)) {
            assert(len == without_appendix);
            ++accepted;
        }
    }
    std::cout << "  " << lengths.size() << " prefixos testados, aceitos=" << accepted << std::endl;
    assert(accepted == 1);
}

// Nao derruba nem corrompe memoria (rodar tambem sob ASan). Tile ilegivel NAO recusa o documento
// (o resto e recuperavel), mas e CONTADO no DrawLoadReport para a UI avisar.
static void TestCorruptedBuffersDoNotCrash() {
    std::cout << "[Teste 5] Bytes corrompidos nao derrubam o leitor..." << std::endl;
    const Canvas src = BuildFullCanvas();
    std::vector<uint8_t> buffer;
    assert(IsOk(DrawIO::SaveToBuffer(src, buffer)));

    uint32_t state = kCorruptionSeed;
    int rejected = 0;
    int reported = 0;
    for (int round = 0; round < kCorruptionRounds; ++round) {
        std::vector<uint8_t> broken = buffer;
        state = state * 1664525u + 1013904223u;
        const size_t pos = static_cast<size_t>(state >> 8) % broken.size();
        state = state * 1664525u + 1013904223u;
        const uint8_t mask = static_cast<uint8_t>((state >> 8) | 1u);
        broken[pos] ^= mask;
        Canvas dst(1, 1);
        DrawLoadReport report;
        if (!IsOk(DrawIO::LoadFromBuffer(broken.data(), broken.size(), dst, &report))) {
            ++rejected;
        } else if (report.dropped_tiles > 0) {
            ++reported;
        }
    }
    std::cout << "  " << kCorruptionRounds << " corrupcoes: recusadas=" << rejected
              << " abertas_com_aviso=" << reported
              << " sem_efeito_detectavel=" << (kCorruptionRounds - rejected - reported) << std::endl;
    assert(reported > 0);
}

static void TestDamagedTileIsReported() {
    std::cout << "[Teste 6] Um tile corrompido: abre, fica em branco e e REPORTADO..." << std::endl;
    constexpr int32_t kTwoTilesWide = 2 * Tile::SIZE;
    constexpr size_t kBytesIntoZlibStream = 16;
    Canvas src(kTwoTilesWide, Tile::SIZE);
    assert(src.LayerCount() == 1);
    Layer* layer = src.ActiveLayer();
    for (int32_t y = 0; y < Tile::SIZE; ++y) {
        for (int32_t x = 0; x < kTwoTilesWide; ++x) {
            layer->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y), 40, 255));
        }
    }
    std::vector<uint8_t> buffer;
    assert(IsOk(DrawIO::SaveToBuffer(src, buffer)));

    // Cabecalho do arquivo + da camada + nome + cabecalho do 1o tile + prefixo de 4 bytes do zlib.
    const size_t first_tile_stream = sizeof(DrawFileHeader) + sizeof(DrawLayerHeader) +
                                     layer->Name().size() + sizeof(DrawTileHeader) + 4;
    std::vector<uint8_t> broken = buffer;
    broken[first_tile_stream + kBytesIntoZlibStream] ^= 0xFF;

    Canvas dst(1, 1);
    DrawLoadReport report;
    assert(IsOk(DrawIO::LoadFromBuffer(broken.data(), broken.size(), dst, &report)));
    assert(report.dropped_tiles == 1);
    assert(dst.LayerCount() == 1 && dst.GetLayer(0)->Grid().ActiveTileCount() == 1);
    // O tile que sobreviveu e identico ao original.
    for (const auto& [key, tile] : dst.GetLayer(0)->Grid().Tiles()) {
        const Tile* original = layer->Grid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        assert(original && std::memcmp(tile->Data(), original->Data(), Tile::BYTE_SIZE) == 0);
    }

    // Arquivo integro: relatorio zerado.
    DrawLoadReport clean;
    Canvas intact(1, 1);
    assert(IsOk(DrawIO::LoadFromBuffer(buffer.data(), buffer.size(), intact, &clean)));
    assert(clean.dropped_tiles == 0);

    // Mesmo caminho que a UI usa: FileManager::OpenDocument repassa o relatorio.
    WriteBytes(kPathB, broken);
    FileManager manager;
    DrawLoadReport via_manager;
    Canvas opened(1, 1);
    assert(IsOk(manager.OpenDocument(kPathB, opened, &via_manager)));
    assert(via_manager.dropped_tiles == 1);
}

// Tinta que o Mover empurrou para fora volta inteira; o arquivo exagerado perde só o excesso.
static void TestInkOutsideTheSheet() {
    std::cout << "[Teste 7] Tinta fora da folha: guardada, com limite..." << std::endl;
    constexpr int kSide = 256;             // folha de um ladrilho
    constexpr int kFarTiles = 1500;        // passa da folga de uma folha deste tamanho
    const Color32 ink(10, 20, 30, 255);

    Canvas moved(kSide, kSide, 300.0);
    moved.ActiveLayer()->Grid().SetPixel(5, 5, ink);
    moved.ActiveLayer()->Grid().SetPixel(-10, 5, ink);
    moved.ActiveLayer()->Grid().SetPixel(5, kSide * 3, ink);
    std::vector<uint8_t> bytes;
    assert(IsOk(DrawIO::SaveToBuffer(moved, bytes)));
    Canvas loaded(1, 1);
    DrawLoadReport report;
    assert(IsOk(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), loaded, &report)));
    assert(report.dropped_tiles == 0);
    assert(SameGrid(moved.ActiveLayer()->Grid(), loaded.ActiveLayer()->Grid()));

    Canvas hostile(kSide, kSide, 300.0);
    for (int i = 0; i < kFarTiles; ++i) {
        hostile.ActiveLayer()->Grid().SetPixel(kSide * (1000 + i), 0, ink);
    }
    hostile.ActiveLayer()->Grid().SetPixel(5, 5, ink);
    assert(IsOk(DrawIO::SaveToBuffer(hostile, bytes)));
    assert(IsOk(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), loaded, &report)));
    const size_t kept = loaded.ActiveLayer()->Grid().ActiveTileCount();
    std::cout << "  " << bytes.size() / 1024 << " KB, " << kept << " ladrilhos guardados, "
              << report.dropped_tiles << " descartados" << std::endl;
    assert(report.dropped_tiles > 0 && kept + report.dropped_tiles == kFarTiles + 1);
    assert(loaded.ActiveLayer()->Grid().GetPixel(5, 5) == ink);   // dentro da folha nunca sai
}

static void TestImpossibleHeadersAreRejected() {
    std::cout << "[Teste 8] Cabecalho com folha ou camadas impossiveis..." << std::endl;
    std::vector<uint8_t> good;
    assert(IsOk(DrawIO::SaveToBuffer(Canvas(64, 64, 300.0), good)));
    const auto rejects = [&good](size_t offset, uint32_t value) {
        std::vector<uint8_t> bad = good;
        std::memcpy(bad.data() + offset, &value, sizeof(value));
        Canvas out(1, 1);
        return DrawIO::LoadFromBuffer(bad.data(), bad.size(), out) == Status::CorruptedData;
    };
    assert(rejects(offsetof(DrawFileHeader, width), 0));
    assert(rejects(offsetof(DrawFileHeader, width), kMaxCanvasDimensionPx + 1));
    assert(rejects(offsetof(DrawFileHeader, height), 4000000000u));
    assert(rejects(offsetof(DrawFileHeader, layer_count), 4000000000u));
}

int main(int, char**) {
    TestBufferMatchesFileBytes();
    TestRoundTripFromBuffer();
    TestInvalidArguments();
    TestTruncatedBuffersAreRejected();
    TestCorruptedBuffersDoNotCrash();
    TestDamagedTileIsReported();
    TestInkOutsideTheSheet();
    TestImpossibleHeadersAreRejected();
    Cleanup();
    std::cout << "DrawIOBuffer: todos os testes passaram." << std::endl;
    return 0;
}
