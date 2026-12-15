#pragma once

// Fixture compartilhada pelos testes de I/O de Linework. Cada executavel inclui este header
// numa unica TU, entao nao ha ODR entre eles; o namespace nomeado evita colisao de nomes.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/io/draw_format.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/io/file_manager.hpp"
#include "../src/io/image_exporter.hpp"
#include "../src/io/sai2_writer.hpp"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

using namespace Draw;


namespace LineworkIoFixture {
// Ligação interna: cada teste tem a própria cópia (o prefixo dos arquivos temporários muda por teste,
// e os testes dividem o mesmo executável em test_suite_engine).
namespace {

#ifndef DRAW_TEST_TMP_PREFIX
#define DRAW_TEST_TMP_PREFIX "io"
#endif
#ifndef DRAW_TEST_GOLDEN_DIR
#define DRAW_TEST_GOLDEN_DIR ""
#endif



const std::string kPathA = std::string("/tmp/opencode/test_linework_") + DRAW_TEST_TMP_PREFIX + "_a.draw";
const std::string kPathB = std::string("/tmp/opencode/test_linework_") + DRAW_TEST_TMP_PREFIX + "_b.draw";
const std::string kPathV1 = std::string("/tmp/opencode/test_linework_") + DRAW_TEST_TMP_PREFIX + "_v1.draw";
const std::string kPathGoldenTmp = std::string("/tmp/opencode/test_linework_") + DRAW_TEST_TMP_PREFIX + "_golden.ppm";
const std::string kPathGolden = std::string(DRAW_TEST_GOLDEN_DIR) + "/linework_golden.ppm";

[[maybe_unused]] ControlNode Node(double x, double y, float pressure = 1, float weight = 4,
                 Color32 color = Color32::Black()) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.pressure = pressure;
    n.weight = weight;
    n.color = color;
    return n;
}

[[maybe_unused]] LineworkStroke Stroke(std::vector<ControlNode> nodes, bool closed = false,
                      LineworkInterpolation interpolation = LineworkInterpolation::Smooth) {
    LineworkStroke s;
    s.nodes = std::move(nodes);
    s.is_closed = closed;
    s.interpolation = interpolation;
    return s;
}

[[maybe_unused]] void Cleanup() {
    std::remove(kPathA.c_str());
    std::remove(kPathB.c_str());
    std::remove(kPathV1.c_str());
}

[[maybe_unused]] size_t FileSize(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    return f.good() ? static_cast<size_t>(f.tellg()) : 0;
}

[[maybe_unused]] std::vector<uint8_t> ReadFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

[[maybe_unused]] void WriteBytes(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::remove(path.c_str());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

[[maybe_unused]] bool SameGrid(const SparseGrid& a, const SparseGrid& b) {
    if (a.ActiveTileCount() != b.ActiveTileCount()) {
        return false;
    }
    for (const auto& [key, tile] : a.Tiles()) {
        const Tile* other = b.GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
        if (!other || std::memcmp(tile->Data(), other->Data(), Tile::BYTE_SIZE) != 0) {
            return false;
        }
    }
    return true;
}

[[maybe_unused]] bool SameNodes(const std::vector<ControlNode>& a, const std::vector<ControlNode>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].position.x != b[i].position.x || a[i].position.y != b[i].position.y ||
            a[i].pressure != b[i].pressure || a[i].weight != b[i].weight || a[i].color != b[i].color) {
            return false;
        }
    }
    return true;
}

[[maybe_unused]] bool SameModel(const LineworkModel& a, const LineworkModel& b) {
    if (a.Strokes().size() != b.Strokes().size() || a.NextId() != b.NextId()) {
        return false;
    }
    for (size_t i = 0; i < a.Strokes().size(); ++i) {
        const LineworkStroke& x = a.Strokes()[i];
        const LineworkStroke& y = b.Strokes()[i];
        if (x.id != y.id || x.is_closed != y.is_closed || x.interpolation != y.interpolation ||
            x.bounds.x0 != y.bounds.x0 || x.bounds.x1 != y.bounds.x1 ||
            x.bounds.y0 != y.bounds.y0 || x.bounds.y1 != y.bounds.y1 ||
            !SameNodes(x.nodes, y.nodes)) {
            return false;
        }
    }
    return true;
}

// Tamanho exato do apêndice Linework de um canvas (para truncar e simular o leitor antigo).
[[maybe_unused]] size_t AppendixSize(const Canvas& canvas) {
    size_t total = sizeof(DrawLineworkChunkHeader);
    size_t layers = 0;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* l = canvas.GetLayer(i);
        if (!l || !l->IsLinework() || !l->Linework()) {
            continue;
        }
        ++layers;
        total += sizeof(DrawLineworkLayerHeader);
        for (const LineworkStroke& s : l->Linework()->Strokes()) {
            total += sizeof(DrawLineworkStrokeHeader) + s.nodes.size() * sizeof(DrawLineworkNode);
        }
    }
    return layers > 0 ? total : 0;
}

// Salva e remove o apêndice: simula um arquivo gravado pela F8c (layer_type=1, pixels achatados,
// sem traços) ou a leitura de um arquivo novo por um build antigo.
[[maybe_unused]] void SaveWithoutAppendix(const Canvas& src, const std::string& dst_path) {
    std::remove(kPathA.c_str());
    assert(IsOk(DrawIO::Save(kPathA, src)));
    const size_t appendix = AppendixSize(src);
    const size_t full = FileSize(kPathA);
    assert(full > appendix);
    std::remove(dst_path.c_str());
    std::ifstream in(kPathA, std::ios::binary);
    std::ofstream out(dst_path, std::ios::binary);
    std::vector<char> buf(full - appendix);
    in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
    out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
}

[[maybe_unused]] void RasterizeAll(Canvas& canvas) {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* l = canvas.GetLayer(i);
        if (l && l->IsLinework() && l->Linework()) {
            RasterizeAllLinework(*l->Linework(), l->Grid());
        }
    }
}

// Canvas canônico da golden image versionada. Qualquer mudança no rasterizador, na spline, na
// interpolação de cor/pressão ou no blend altera estes bytes. Gerar com:
//   ./test_linework_io --generate-golden
[[maybe_unused]] Canvas BuildGoldenCanvas() {
    Canvas c(160, 120, 300.0);
    c.SetPaperColor(Color32(255, 255, 255, 255));
    Layer* base = c.ActiveLayer();
    if (base) {
        for (int y = 10; y < 20; ++y) {
            for (int x = 10; x < 30; ++x) {
                base->Grid().SetPixel(x, y, Color32(220, 230, 240, 255));
            }
        }
    }
    LineworkModel& m = *c.AddLayer("Golden", LayerType::VectorLinework)->Linework();
    m.AddStroke(Stroke({Node(20, 90, 0.4f, 10, Color32(200, 30, 30)),
                         Node(60, 25, 1.6f, 4, Color32(30, 180, 40)),
                         Node(120, 35, 0.8f, 14, Color32(40, 60, 220)),
                         Node(140, 95, 2.0f, 6, Color32(20, 20, 20))}, true));
    m.AddStroke(Stroke({Node(15, 20), Node(80, 70), Node(150, 55)},
                         false, LineworkInterpolation::Linear));
    m.AddStroke(Stroke({Node(75, 100, 1.2f, 16, Color32(240, 160, 10))}));
    RasterizeAll(c);
    return c;
}

[[maybe_unused]] Canvas BuildCanvas() {
    Canvas canvas(512, 384, 300.0);
    Layer* base = canvas.ActiveLayer();
    if (base) {
        base->SetName("Fundo");
        for (int y = 20; y < 40; ++y) {
            for (int x = 20; x < 60; ++x) {
                base->Grid().SetPixel(x, y, Color32(30, 80, 200, 255));
            }
        }
    }

    Layer* lw1 = canvas.AddLayer("Linhas A", LayerType::VectorLinework).get();
    LineworkModel& m1 = *lw1->Linework();
    m1.AddStroke(Stroke({Node(40, 40, 0.5f, 8, Color32(200, 20, 20)),
                          Node(150, 90, 1.5f, 3, Color32(20, 200, 20)),
                          Node(300, 40, 2.0f, 12, Color32(20, 20, 200)),
                          Node(300, 160, 0.25f, 6)}, true));
    m1.AddStroke(Stroke({Node(20, 200), Node(200, 220), Node(400, 190)},
                         false, LineworkInterpolation::Linear));
    // next_id fica acima de max(id)+1: apaga o último traço criado
    const LineworkStrokeId removed = m1.AddStroke(Stroke({Node(60, 300), Node(180, 320)}));
    m1.RemoveStroke(removed);

    Layer* lw2 = canvas.AddLayer("Linhas B", LayerType::VectorLinework).get();
    lw2->Linework()->AddStroke(Stroke({Node(250, 280, 1.75f, 9, Color32(240, 130, 10))}));

    RasterizeAll(canvas);
    return canvas;
}

} // namespace
} // namespace LineworkIoFixture
