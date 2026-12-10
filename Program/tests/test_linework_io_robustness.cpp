#include "linework_io_fixture.hpp"

using namespace Draw;
using namespace LineworkIoFixture;

static void TestLegacyF8cRoundTripKeepsPixels() {
    std::cout << "[Test 10] Arquivo legado F8c (sem apêndice) pode ser re-salvo sem perder pixels..." << std::endl;
    Canvas src = BuildCanvas();
    Layer* lw = src.GetLayer(src.LayerCount() - 2);
    SaveWithoutAppendix(src, kPathB);

    Canvas opened(1, 1);
    assert(IsOk(DrawIO::Load(kPathB, opened)));
    Layer* l1 = opened.FindLayerById(lw->Id());
    assert(l1 && l1->Type() == LayerType::Raster && l1->Grid().ActiveTileCount() > 0);

    // Re-salvar NÃO deve criar Linework vazia nem apagar os tiles achatados
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, opened)));
    assert(AppendixSize(opened) == 0);
    Canvas reopened(1, 1);
    assert(IsOk(DrawIO::Load(kPathA, reopened)));
    Layer* l2 = reopened.FindLayerById(lw->Id());
    assert(l2 && l2->Type() == LayerType::Raster);
    assert(SameGrid(l2->Grid(), lw->Grid()));
}


static void TestTruncatedChunkHeader() {
    std::cout << "[Test 11] Header de apêndice truncado (1..27 bytes) é CorruptedData..." << std::endl;
    Canvas src = BuildCanvas();
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    const auto bytes = ReadFile(kPathA);
    const size_t base = bytes.size() - AppendixSize(src);
    for (size_t k = 1; k < sizeof(DrawLineworkChunkHeader); ++k) {
        auto cut = bytes;
        cut.resize(base + k);
        WriteBytes(kPathB, cut);
        Canvas dst(1, 1);
        assert(DrawIO::Load(kPathB, dst) == Status::CorruptedData);
    }
}


static void TestMalformedStrokeAndNextId() {
    std::cout << "[Test 12] Traço sem nós e next_id impossível são rejeitados..." << std::endl;
    Canvas src = BuildCanvas();
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    auto bytes = ReadFile(kPathA);
    const size_t base = bytes.size() - AppendixSize(src) +
                        sizeof(DrawLineworkChunkHeader) + sizeof(DrawLineworkLayerHeader);

    auto no_nodes = bytes;
    const size_t node_count_off = base + offsetof(DrawLineworkStrokeHeader, node_count);
    std::memset(no_nodes.data() + node_count_off, 0, sizeof(uint32_t));
    WriteBytes(kPathB, no_nodes);
    Canvas dst(1, 1);
    assert(DrawIO::Load(kPathB, dst) == Status::CorruptedData);

    auto bad_next = bytes;
    const size_t next_id_off = bytes.size() - AppendixSize(src) +
                               sizeof(DrawLineworkChunkHeader) + offsetof(DrawLineworkLayerHeader, next_id);
    std::memset(bad_next.data() + next_id_off, 0xFF, sizeof(uint32_t));
    WriteBytes(kPathB, bad_next);
    Canvas dst2(1, 1);
    assert(DrawIO::Load(kPathB, dst2) == Status::CorruptedData);
}

int main(int, char**) {
    Cleanup();
    TestLegacyF8cRoundTripKeepsPixels();
    TestTruncatedChunkHeader();
    TestMalformedStrokeAndNextId();
    Cleanup();
    std::cout << "LineworkIORobustness: todos os testes passaram." << std::endl;
    return 0;
}
