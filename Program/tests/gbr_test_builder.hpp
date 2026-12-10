#pragma once
// Monta .gbr/.gih sintéticos segundo specs/06_KRITA_GIMP_BRUSH_FORMATS.md (big-endian).

#include "abr_test_builder.hpp"
#include <string>
#include <vector>

namespace GbrTest {

using AbrTest::Bytes;

struct GbrSpec {
    uint32_t version = 2;
    int width = 0;
    int height = 0;
    uint32_t bytes = 1;              // 1 = cobertura, 4 = RGBA
    std::vector<uint8_t> pixels;
    uint32_t spacing = 20;
    std::string name = "Ponta";      // bytes crus (UTF-8 na v2, Latin-1 na v1)
};

inline GbrSpec GrayGbr(int w, int h, int seed, const std::string& name) {
    GbrSpec g;
    g.width = w;
    g.height = h;
    g.pixels = AbrTest::PatternMask(w, h, seed);
    g.name = name;
    return g;
}

inline std::vector<uint8_t> BuildGbr(const GbrSpec& g) {
    Bytes out;
    const uint32_t fixed = g.version == 1 ? 20 : 28;
    out.U32(fixed + static_cast<uint32_t>(g.name.size()) + 1);
    out.U32(g.version);
    out.U32(static_cast<uint32_t>(g.width));
    out.U32(static_cast<uint32_t>(g.height));
    out.U32(g.bytes);
    if (g.version != 1) {
        out.Text("GIMP");
        out.U32(g.spacing);
    }
    out.Text(g.name.c_str());
    out.U8(0);
    out.Raw(g.pixels);
    return out.b;
}

inline std::vector<uint8_t> BuildGih(const std::string& name, const std::vector<GbrSpec>& frames) {
    Bytes out;
    out.Text(name.c_str());
    out.U8('\n');
    out.Text((std::to_string(frames.size()) + " ncells:1 dim:1 rank0:1 selection0:random").c_str());
    out.U8('\n');
    for (const GbrSpec& frame : frames) out.Raw(BuildGbr(frame));
    return out.b;
}

} // namespace GbrTest
