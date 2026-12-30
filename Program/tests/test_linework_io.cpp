#include "linework_io_fixture.hpp"
#include "../src/core/linework/linework_cut.hpp"

using namespace Draw;
using namespace LineworkIoFixture;


static void TestSai2WarnsAboutLinework() {
    std::cout << "[Test 1] .sai2 avisa que Linework não é representável..." << std::endl;
    Canvas canvas(256, 256);
    canvas.AddLayer("Linhas", LayerType::VectorLinework);
    const Sai2CompatibilityReport report = Sai2Writer::CheckCompatibility(canvas);
    assert(!report.is_fully_representable);
    bool found = false;
    for (const auto& w : report.warnings) {
        if (w.find("Linework") != std::string::npos) {
            found = true;
        }
    }
    assert(found);
}

static void TestDrawReaderRecognizesLineworkType() {
    std::cout << "[Test 2] Camada Linework vazia é promovida PELO apêndice (não pelo layer_type=1)..." << std::endl;
    Canvas src(256, 256);
    src.AddLayer("Linhas", LayerType::VectorLinework);
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));

    Canvas dst(1, 1);
    assert(IsOk(DrawIO::Load(kPathA, dst)));
    assert(dst.LayerCount() == src.LayerCount());
    assert(dst.GetLayer(dst.LayerCount() - 1)->Type() == LayerType::VectorLinework);
    assert(dst.GetLayer(dst.LayerCount() - 1)->Linework() != nullptr);
}

static void TestRoundTripAndGoldenImage() {
    std::cout << "[Test 3] Round-trip preserva traços, ids, ordem, pixels e imagem golden..." << std::endl;
    Canvas src = BuildCanvas();
    const size_t src_linework_layers = 2;
    const RasterImageBuffer golden = ImageExporter::RenderToRgba(src);
    assert(!golden.rgba8888.empty());

    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    assert(AppendixSize(src) > 0);

    Canvas dst(1, 1);
    assert(IsOk(DrawIO::Load(kPathA, dst)));
    assert(dst.LayerCount() == src.LayerCount());
    assert(dst.Width() == src.Width() && dst.Height() == src.Height());

    size_t checked = 0;
    for (size_t i = 0; i < src.LayerCount(); ++i) {
        const Layer* a = src.GetLayer(i);
        const Layer* b = dst.GetLayer(i);
        assert(a && b && a->Id() == b->Id() && a->Type() == b->Type());
        if (a->IsLinework()) {
            assert(a->Linework() && b->Linework());
            assert(SameModel(*a->Linework(), *b->Linework()));
            assert(SameGrid(a->Grid(), b->Grid()));
            ++checked;
        }
    }
    assert(checked == src_linework_layers);

    // Golden image: mesmo RGBA byte a byte antes e depois de salvar/reabrir
    const RasterImageBuffer rendered = ImageExporter::RenderToRgba(dst);
    assert(rendered.width == golden.width && rendered.height == golden.height);
    assert(rendered.rgba8888 == golden.rgba8888);
}

static void TestIdsAndNextIdSurvive() {
    std::cout << "[Test 4] Ids e next_id restaurados; novo traço não reusa id..." << std::endl;
    Canvas src = BuildCanvas();
    const LineworkModel& original = *src.GetLayer(src.LayerCount() - 2)->Linework();
    const LineworkStrokeId max_id = original.Strokes().back().id;
    const LineworkStrokeId saved_next = original.NextId();
    assert(saved_next > max_id + 1);   // exercita o caso "apagou o último traço"

    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    Canvas dst(1, 1);
    assert(IsOk(DrawIO::Load(kPathA, dst)));
    LineworkModel* restored = dst.FindLayerById(src.GetLayer(src.LayerCount() - 2)->Id())->Linework();
    assert(restored && restored->NextId() == saved_next);
    const LineworkStrokeId fresh = restored->AddStroke(Stroke({Node(10, 10), Node(20, 20)}));
    assert(fresh == saved_next);
    assert(fresh > max_id);
}

static void TestDeterministicFileBytes() {
    // 2 saves no MESMO processo. A ordenação dos tiles (CollectNonEmptyTiles) garante também
    // independência da implementação de unordered_map entre plataformas; cross-process não é
    // exercitado aqui (exigiria um segundo executável).
    std::cout << "[Test 5] Mesmo documento salvo 2x gera arquivo idêntico byte a byte..." << std::endl;
    Canvas src = BuildCanvas();
    std::remove(kPathA.c_str());
    std::remove(kPathB.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    assert(IsOk(DrawIO::Save(kPathB, src)));
    assert(ReadFile(kPathA) == ReadFile(kPathB));
}

static void TestV1FilesAndGracefulDegradation() {
    std::cout << "[Test 6] Arquivo v1 abre; apêndice removido deixa os pixels achatados..." << std::endl;
    Canvas plain(128, 128);
    plain.ActiveLayer()->Grid().SetPixel(10, 10, Color32(255, 0, 0, 255));
    std::remove(kPathV1.c_str());
    assert(IsOk(DrawIO::Save(kPathV1, plain)));
    const auto bytes = ReadFile(kPathV1);
    assert(bytes.size() < sizeof(DrawLineworkChunkHeader) ||
           std::search(bytes.begin(), bytes.end(), DRAW_LINEWORK_MAGIC,
                       DRAW_LINEWORK_MAGIC + sizeof(DRAW_LINEWORK_MAGIC)) == bytes.end());
    Canvas loaded(1, 1);
    assert(IsOk(DrawIO::Load(kPathV1, loaded)));
    assert(loaded.GetLayer(0)->Grid().GetPixel(10, 10).r == 255);
    assert(loaded.GetLayer(0)->Type() == LayerType::Raster);

    // Sem o apêndice, layer_type=1 é LEGADO da F8c: abre como Raster com os pixels achatados.
    // (Promover para Linework aqui apagaria o desenho no próximo save — ver Test 10.)
    Canvas src = BuildCanvas();
    Layer* lw = src.GetLayer(src.LayerCount() - 2);
    assert(lw && lw->IsLinework() && lw->Grid().ActiveTileCount() > 0);
    SaveWithoutAppendix(src, kPathB);
    Canvas degraded(1, 1);
    assert(IsOk(DrawIO::Load(kPathB, degraded)));
    Layer* dl = degraded.FindLayerById(lw->Id());
    assert(dl && dl->Type() == LayerType::Raster);
    assert(dl->Linework() == nullptr);
    assert(SameGrid(dl->Grid(), lw->Grid()));
}

static void TestCorruptedAppendix() {
    std::cout << "[Test 7] Apêndice corrompido é rejeitado sem crash..." << std::endl;
    Canvas src = BuildCanvas();
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    auto bytes = ReadFile(kPathA);

    // Versão desconhecida
    auto wrong_version = bytes;
    const size_t version_off = FileSize(kPathA) - AppendixSize(src) + sizeof(DrawLineworkChunkHeader::magic);
    wrong_version[version_off] = 99;
    std::remove(kPathB.c_str());
    {
        std::ofstream out(kPathB, std::ios::binary);
        out.write(reinterpret_cast<const char*>(wrong_version.data()), static_cast<std::streamsize>(wrong_version.size()));
    }
    Canvas dst(1, 1);
    assert(DrawIO::Load(kPathB, dst) == Status::UnsupportedVersion);

    // Apêndice truncado no meio de um nó
    auto truncated = bytes;
    truncated.resize(bytes.size() - 3);
    std::remove(kPathB.c_str());
    {
        std::ofstream out(kPathB, std::ios::binary);
        out.write(reinterpret_cast<const char*>(truncated.data()), static_cast<std::streamsize>(truncated.size()));
    }
    Canvas dst2(1, 1);
    assert(DrawIO::Load(kPathB, dst2) == Status::CorruptedData);
}

static void TestAppendOnlyWhenLineworkExists() {
    std::cout << "[Test 8] Documento sem Linework não ganha apêndice..." << std::endl;
    Canvas plain(64, 64);
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, plain)));
    assert(AppendixSize(plain) == 0);
    // O arquivo termina exatamente após o último tile: nenhum magic de apêndice
    const auto bytes = ReadFile(kPathA);
    assert(std::search(bytes.begin(), bytes.end(), DRAW_LINEWORK_MAGIC,
                        DRAW_LINEWORK_MAGIC + sizeof(DRAW_LINEWORK_MAGIC)) == bytes.end());
}

static void TestAppFilePathRoundTrip() {
    std::cout << "[Test 13] Caminho real do app (FileManager::SaveDocument/OpenDocument) preserva Linework..." << std::endl;
    Canvas src = BuildCanvas();
    FileManager fm;
    std::remove(kPathA.c_str());
    assert(IsOk(fm.SaveDocument(kPathA, src)));
    assert(AppendixSize(src) > 0);

    Canvas dst(1, 1);
    assert(IsOk(fm.OpenDocument(kPathA, dst)));
    assert(dst.LayerCount() == src.LayerCount());
    for (size_t i = 0; i < src.LayerCount(); ++i) {
        const Layer* a = src.GetLayer(i);
        const Layer* b = dst.GetLayer(i);
        assert(a && b && a->Id() == b->Id() && a->Type() == b->Type());
        if (a->IsLinework()) {
            assert(b->Linework());
            assert(SameModel(*a->Linework(), *b->Linework()));
            assert(SameGrid(a->Grid(), b->Grid()));
        }
    }
}

static void TestVersionedGoldenImage() {
    std::cout << "[Test 9] Golden image versionada (P6 PPM) bate byte a byte..." << std::endl;
    const auto reference = ReadFile(kPathGolden);
    assert(!reference.empty());
    Canvas canvas = BuildGoldenCanvas();
    // Sem papel: o golden foi gravado quando o papel nunca entrava na exportação (F42a corrigiu).
    assert(IsOk(ImageExporter::Export(kPathGoldenTmp, canvas, /*flatten_paper=*/false)));
    const auto produced = ReadFile(kPathGoldenTmp);
    assert(produced == reference);
    std::remove(kPathGoldenTmp.c_str());
}

static void TestCutStrokesSurvive() {
    std::cout << "[Test 14] Traço cortado volta com a mesma forma; o leitor de antes ainda abre o arquivo..." << std::endl;
    Canvas src(256, 256);
    LineworkModel& model = *src.AddLayer("Linhas", LayerType::VectorLinework)->Linework();
    const LineworkStroke curve = Stroke({Node(20, 40), Node(90, 200), Node(160, 30), Node(230, 180)});
    for (LineworkStroke& piece : RemainingPieces(curve, {{1.2, 1.5}})) {
        model.AddStroke(std::move(piece));
    }
    RasterizeAll(src);
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    Canvas dst(1, 1);
    assert(IsOk(DrawIO::Load(kPathA, dst)));
    const Layer* back = dst.GetLayer(1);
    assert(back->Linework() && back->Linework()->Strokes().size() == 2);
    for (size_t s = 0; s < 2; ++s) {
        const auto& before = model.Strokes()[s].nodes;
        const auto& after = back->Linework()->Strokes()[s].nodes;
        assert(before.size() == after.size() && std::equal(before.begin(), before.end(), after.begin(), Draw::SameNode));
    }
    assert(SameGrid(src.GetLayer(1)->Grid(), back->Grid()));

    // Sem o último apêndice (o que um build antigo enxerga): abre, com as direções automáticas.
    const std::vector<uint8_t> bytes = ReadFile(kPathA);
    const std::string magic(DRAW_LINEWORK_TANGENT_MAGIC);
    const auto at = std::search(bytes.begin(), bytes.end(), magic.begin(), magic.end());
    assert(at != bytes.end());
    WriteBytes(kPathB, std::vector<uint8_t>(bytes.begin(), at));
    Canvas old(1, 1);
    assert(IsOk(DrawIO::Load(kPathB, old)));
    assert(old.GetLayer(1)->Linework()->Strokes().size() == 2 && !old.GetLayer(1)->Linework()->Strokes()[1].nodes[0].tangent_out);

    // Truncado, nó fora do traço e direção infinita: recusados.
    WriteBytes(kPathB, std::vector<uint8_t>(bytes.begin(), bytes.end() - 5));
    assert(!IsOk(DrawIO::Load(kPathB, old)));
    const size_t record = static_cast<size_t>(at - bytes.begin()) + sizeof(DrawLineworkTangentChunkHeader);
    std::vector<uint8_t> bad = bytes;
    bad[record + offsetof(DrawLineworkTangent, node)] = 0xFF;
    WriteBytes(kPathB, bad);
    assert(!IsOk(DrawIO::Load(kPathB, old)));
    bad = bytes;
    for (size_t field : {offsetof(DrawLineworkTangent, in_x), offsetof(DrawLineworkTangent, out_x)}) {
        std::fill_n(bad.begin() + static_cast<std::ptrdiff_t>(record + field), sizeof(double), uint8_t{0xFF});
    }
    WriteBytes(kPathB, bad);
    assert(!IsOk(DrawIO::Load(kPathB, old)));
}

int main(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "--generate-golden") {
        Canvas canvas = BuildGoldenCanvas();
        const bool ok = IsOk(ImageExporter::Export(kPathGolden, canvas, /*flatten_paper=*/false));
        std::cout << (ok ? "golden gerada: " : "FALHA ao gerar golden: ") << kPathGolden << std::endl;
        return ok ? 0 : 1;
    }
    Cleanup();
    TestSai2WarnsAboutLinework();
    TestDrawReaderRecognizesLineworkType();
    TestRoundTripAndGoldenImage();
    TestIdsAndNextIdSurvive();
    TestDeterministicFileBytes();
    TestV1FilesAndGracefulDegradation();
    TestCorruptedAppendix();
    TestAppendOnlyWhenLineworkExists();
    TestVersionedGoldenImage();
    TestAppFilePathRoundTrip();
    TestCutStrokesSurvive();
    Cleanup();
    std::cout << "LineworkIO: todos os testes passaram." << std::endl;
    return 0;
}
