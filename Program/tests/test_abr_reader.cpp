// SPEC-005 — leitor .abr (pontas amostradas). Vetores sintetizados pelo abr_test_builder.hpp:
// v1/v2/v6/v10, cru/PackBits/16 bits, computado pulado, toda truncagem e bytes trocados sem crash.
#include "../src/io/abr_reader.hpp"
#include "abr_test_builder.hpp"
#include <cassert>
#include <iostream>

using namespace Draw;
using namespace AbrTest;

namespace {

void AssertSameTip(const AbrTip& got, const TipSpec& want) {
    assert(got.width == want.width);
    assert(got.height == want.height);
    assert(got.mask == want.mask);
}

// Nenhuma ponta devolvida pode ter máscara de tamanho diferente de largura × altura.
void AssertWellFormed(const AbrReadResult& r) {
    assert(r.ok == !r.tips.empty());
    assert(r.ok || !r.error.empty());
    for (const AbrTip& tip : r.tips) {
        assert(tip.width >= 1 && tip.height >= 1);
        assert(tip.width <= kAbrMaxTipDimensionPx && tip.height <= kAbrMaxTipDimensionPx);
        assert(tip.mask.size() == static_cast<std::size_t>(tip.width) * static_cast<std::size_t>(tip.height));
    }
}

void TestV1Raw() {
    std::cout << "[1] v1 cru 8 bits, espaçamento..." << std::endl;
    V12Record rec;
    rec.tip = MakeTip(13, 7, 1, Encoding::Raw8);
    rec.tip.spacing = 30;
    const auto file = BuildV12(1, {rec});
    const AbrReadResult r = ReadAbr(file.data(), file.size());
    assert(r.ok && r.error.empty() && r.version == 1);
    assert(r.tips.size() == 1);
    AssertSameTip(r.tips[0], rec.tip);
    assert(r.tips[0].name.empty());
    assert(r.tips[0].spacing_percent == 30);
}

void TestV2NamedPackBitsAfterComputed() {
    std::cout << "[2] v2: computado pulado, nome UCS-2 com par substituto, PackBits..." << std::endl;
    V12Record computed;
    computed.type = 1;
    V12Record sampled;
    sampled.tip = MakeTip(40, 9, 2, Encoding::PackBits8);
    // "Pá 🎨": P, á, espaço, U+1F3A8 como par substituto.
    sampled.tip.name_units = {0x0050, 0x00E1, 0x0020, 0xD83C, 0xDFA8};
    sampled.tip.spacing = 0;   // 0 = espaçamento desligado -> não informado
    const auto file = BuildV12(2, {computed, sampled});
    const AbrReadResult r = ReadAbr(file.data(), file.size());
    assert(r.ok && r.skipped_computed == 1 && r.skipped_invalid == 0);
    assert(r.tips.size() == 1);
    AssertSameTip(r.tips[0], sampled.tip);
    assert(r.tips[0].name == "P\xC3\xA1 \xF0\x9F\x8E\xA8");
    assert(r.tips[0].spacing_percent == kAbrNoSpacing);
}

void TestV6Variants() {
    std::cout << "[3] v6 subversão 1 cru, v6 subversão 2 PackBits, v10, 16 bits..." << std::endl;
    // Tamanhos ímpares forçam o alinhamento a 4 entre amostras.
    const std::vector<TipSpec> raw = {MakeTip(5, 3, 3, Encoding::Raw8), MakeTip(9, 11, 4, Encoding::Raw8)};
    const std::vector<TipSpec> packed = {MakeTip(33, 6, 5, Encoding::PackBits8),
                                         MakeTip(130, 2, 6, Encoding::PackBits8)};
    const std::vector<TipSpec> wide = {MakeTip(7, 5, 7, Encoding::Raw16)};
    struct Case {
        uint16_t version;
        uint16_t subversion;
        const std::vector<TipSpec>* tips;
    };
    for (const Case& c : {Case{6, 1, &raw}, Case{6, 2, &packed}, Case{10, 2, &packed}, Case{6, 1, &wide}}) {
        const auto file = BuildV6(c.version, c.subversion, *c.tips);
        const AbrReadResult r = ReadAbr(file.data(), file.size());
        assert(r.ok && r.error.empty());
        assert(r.version == c.version && r.subversion == c.subversion);
        assert(r.tips.size() == c.tips->size());
        for (std::size_t i = 0; i < r.tips.size(); ++i) {
            AssertSameTip(r.tips[i], (*c.tips)[i]);
            assert(r.tips[i].name.empty());
            assert(r.tips[i].spacing_percent == kAbrNoSpacing);
        }
    }
}

std::vector<std::vector<uint8_t>> ValidFiles() {
    V12Record computed;
    computed.type = 1;
    V12Record named;
    named.tip = MakeTip(17, 5, 8, Encoding::PackBits8);
    named.tip.name_units = {0x0041, 0x0042};
    return {
        BuildV12(1, {named}),
        BuildV12(2, {computed, named, named}),
        BuildV6(6, 1, {MakeTip(6, 4, 9, Encoding::Raw8), MakeTip(3, 3, 10, Encoding::Raw16)}),
        BuildV6(6, 2, {MakeTip(21, 4, 11, Encoding::PackBits8)}),
    };
}

void TestEveryTruncation() {
    std::cout << "[4] todo prefixo de arquivo válido termina sem crash..." << std::endl;
    std::size_t prefixes = 0;
    for (const auto& file : ValidFiles()) {
        for (std::size_t n = 0; n < file.size(); ++n) {
            AssertWellFormed(ReadAbr(file.data(), n));
            ++prefixes;
        }
    }
    assert(prefixes > 0);
    AssertWellFormed(ReadAbr(nullptr, 0));
}

void TestByteFlips() {
    std::cout << "[5] bytes trocados (LCG determinístico) sem crash..." << std::endl;
    uint32_t state = 12345;
    for (const auto& original : ValidFiles()) {
        for (int round = 0; round < 3000; ++round) {
            std::vector<uint8_t> file = original;
            for (int k = 0; k < 4; ++k) {
                state = state * 1664525u + 1013904223u;
                file[(state >> 8) % file.size()] = static_cast<uint8_t>(state >> 24);
            }
            AssertWellFormed(ReadAbr(file.data(), file.size()));
        }
    }
}

void TestRefusals() {
    std::cout << "[6] versão desconhecida, 8BIM corrompido e PackBits que transborda: recusados..." << std::endl;
    Bytes v3;
    v3.U16(3);
    v3.U16(1);
    AbrReadResult r = ReadAbr(v3.b.data(), v3.b.size());
    assert(!r.ok && r.error.find("não suportada") != std::string::npos);

    auto bad_sub = BuildV6(6, 2, {MakeTip(4, 4, 1, Encoding::Raw8)});
    bad_sub[3] = 3;   // subversão 3
    r = ReadAbr(bad_sub.data(), bad_sub.size());
    assert(!r.ok && r.error.find("não suportada") != std::string::npos);

    auto bad_sig = BuildV6(6, 2, {MakeTip(4, 4, 1, Encoding::Raw8)});
    bad_sig[4] = 'X';   // "8BIM" da primeira seção
    r = ReadAbr(bad_sig.data(), bad_sig.size());
    assert(!r.ok && r.error.find("8BIM") != std::string::npos);

    // Linha PackBits que declara 4 literais numa ponta de largura 2.
    Bytes overflow;
    overflow.U16(1);
    overflow.U16(1);
    Bytes body;
    body.U32(0);
    body.U16(25);
    body.U8(1);
    body.Zeros(8);
    body.I32(0);
    body.I32(0);
    body.I32(1);
    body.I32(2);
    body.U16(8);
    body.U8(1);
    body.U16(5);
    body.U8(3);
    body.Raw({1, 2, 3, 4});
    overflow.U16(2);
    overflow.U32(static_cast<uint32_t>(body.b.size()));
    overflow.Raw(body.b);
    r = ReadAbr(overflow.b.data(), overflow.b.size());
    assert(!r.ok && r.skipped_invalid == 1 && r.tips.empty());

    V12Record computed;
    computed.type = 1;
    const auto only_computed = BuildV12(2, {computed});
    r = ReadAbr(only_computed.data(), only_computed.size());
    assert(!r.ok && r.skipped_computed == 1 && r.error.find("computados") != std::string::npos);
}

} // namespace

int main(int, char**) {
    TestV1Raw();
    TestV2NamedPackBitsAfterComputed();
    TestV6Variants();
    TestEveryTruncation();
    TestByteFlips();
    TestRefusals();
    std::cout << "[PASS] AbrReader: all 6 checks passed." << std::endl;
    return 0;
}
