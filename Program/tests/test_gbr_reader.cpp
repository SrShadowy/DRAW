// SPEC-006 §2-§3 — leitor .gbr/.gih (GIMP/Krita). Vetores sintetizados pelo gbr_test_builder.hpp.
#include "../src/io/gbr_reader.hpp"
#include "gbr_test_builder.hpp"
#include <cassert>
#include <iostream>

using namespace Draw;
using namespace GbrTest;

namespace {

void AssertWellFormed(const GbrReadResult& r) {
    assert(r.ok == !r.brushes.empty());
    assert(r.ok || !r.error.empty());
    for (const GbrBrush& b : r.brushes) {
        assert(b.width >= 1 && b.height >= 1);
        assert(b.bytes_per_pixel == kGbrGrayBytes || b.bytes_per_pixel == kGbrRgbaBytes);
        assert(b.pixels.size() == static_cast<std::size_t>(b.width) * b.height * b.bytes_per_pixel);
    }
}

void TestVersion2Gray() {
    std::cout << "[1] v2 cinza: nome UTF-8, espaçamento, pixels..." << std::endl;
    const GbrSpec spec = GrayGbr(11, 6, 1, "Gr\xC3\xA3o");
    const auto file = BuildGbr(spec);
    const GbrReadResult r = ReadGbr(file.data(), file.size());
    assert(r.ok && r.error.empty() && r.brushes.size() == 1);
    const GbrBrush& b = r.brushes[0];
    assert(b.name == "Gr\xC3\xA3o");
    assert(b.width == 11 && b.height == 6 && b.bytes_per_pixel == 1);
    assert(b.pixels == spec.pixels);
    assert(b.spacing_percent == 20);
}

void TestVersion1AndRgba() {
    std::cout << "[2] v1 (nome Latin-1, espaçamento padrão) e v2 RGBA..." << std::endl;
    GbrSpec v1 = GrayGbr(4, 3, 2, "Caf\xE9");   // é em Latin-1
    v1.version = 1;
    auto file = BuildGbr(v1);
    GbrReadResult r = ReadGbr(file.data(), file.size());
    assert(r.ok && r.brushes[0].name == "Caf\xC3\xA9");
    assert(r.brushes[0].spacing_percent == kGbrDefaultSpacingPercent);
    assert(r.brushes[0].pixels == v1.pixels);

    GbrSpec rgba;
    rgba.width = 3;
    rgba.height = 2;
    rgba.bytes = 4;
    rgba.pixels = AbrTest::PatternMask(12, 2, 3);
    file = BuildGbr(rgba);
    r = ReadGbr(file.data(), file.size());
    assert(r.ok && r.brushes[0].bytes_per_pixel == kGbrRgbaBytes);
    assert(r.brushes[0].pixels == rgba.pixels);
}

void TestPipe() {
    std::cout << "[3] .gih: nome da 1ª linha e todos os quadros..." << std::endl;
    const std::vector<GbrSpec> frames = {GrayGbr(5, 5, 1, "a"), GrayGbr(7, 3, 2, "b"), GrayGbr(2, 9, 3, "c")};
    const auto file = BuildGih("Folhas", frames);
    const GbrReadResult r = ReadGih(file.data(), file.size());
    assert(r.ok && r.error.empty() && r.pipe_name == "Folhas");
    assert(r.brushes.size() == 3);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        assert(r.brushes[i].pixels == frames[i].pixels);
        assert(r.brushes[i].name == frames[i].name);
    }
}

std::vector<std::pair<bool, std::vector<uint8_t>>> ValidFiles() {
    GbrSpec v1 = GrayGbr(3, 4, 5, "v1");
    v1.version = 1;
    return {
        {false, BuildGbr(GrayGbr(9, 4, 4, "x"))},
        {false, BuildGbr(v1)},
        {true, BuildGih("p", {GrayGbr(3, 3, 1, "a"), GrayGbr(4, 2, 2, "b")})},
    };
}

GbrReadResult Read(bool pipe, const uint8_t* data, std::size_t size) {
    return pipe ? ReadGih(data, size) : ReadGbr(data, size);
}

void TestTruncationAndFlips() {
    std::cout << "[4] todo prefixo e bytes trocados terminam sem crash..." << std::endl;
    uint32_t state = 777;
    for (const auto& [pipe, file] : ValidFiles()) {
        for (std::size_t n = 0; n < file.size(); ++n) {
            AssertWellFormed(Read(pipe, file.data(), n));
        }
        for (int round = 0; round < 3000; ++round) {
            std::vector<uint8_t> copy = file;
            for (int k = 0; k < 4; ++k) {
                state = state * 1664525u + 1013904223u;
                copy[(state >> 8) % copy.size()] = static_cast<uint8_t>(state >> 24);
            }
            AssertWellFormed(Read(pipe, copy.data(), copy.size()));
        }
    }
    AssertWellFormed(ReadGbr(nullptr, 0));
    AssertWellFormed(ReadGih(nullptr, 0));
}

void TestRefusals() {
    std::cout << "[5] assinatura, versão, profundidade e espaçamento inválidos: recusados..." << std::endl;
    auto bad_magic = BuildGbr(GrayGbr(2, 2, 1, "m"));
    bad_magic[20] = 'X';
    GbrReadResult r = ReadGbr(bad_magic.data(), bad_magic.size());
    assert(!r.ok && r.error.find("GIMP") != std::string::npos);

    GbrSpec v3 = GrayGbr(2, 2, 1, "v");
    v3.version = 3;
    auto file = BuildGbr(v3);
    r = ReadGbr(file.data(), file.size());
    assert(!r.ok && r.error.find("não suportada") != std::string::npos);

    GbrSpec depth = GrayGbr(2, 2, 1, "d");
    depth.bytes = 3;
    depth.pixels.resize(12);
    file = BuildGbr(depth);
    r = ReadGbr(file.data(), file.size());
    assert(!r.ok);

    GbrSpec spacing = GrayGbr(2, 2, 1, "s");
    spacing.spacing = 1001;
    file = BuildGbr(spacing);
    r = ReadGbr(file.data(), file.size());
    assert(!r.ok && r.error.find("1000") != std::string::npos);

    const std::vector<uint8_t> zero_frames = {'n', '\n', '0', '\n'};
    r = ReadGih(zero_frames.data(), zero_frames.size());
    assert(!r.ok && !r.error.empty());
}

} // namespace

int main(int, char**) {
    TestVersion2Gray();
    TestVersion1AndRgba();
    TestPipe();
    TestTruncationAndFlips();
    TestRefusals();
    std::cout << "[PASS] GbrReader: all 5 checks passed." << std::endl;
    return 0;
}
