// SPEC-006 §6 — leitor zip do .bundle: stored/deflate, CRC conferido, criptografia/zip64 recusados,
// bomba (mais saída que o declarado) recusada, toda truncagem e trocas de byte sem crash.
#include "../src/io/zip_reader.hpp"
#include "zip_test_builder.hpp"
#include <cassert>
#include <iostream>

using namespace Draw;
using namespace ZipTest;

namespace {

std::vector<uint8_t> Payload(std::size_t n, int seed) {
    std::vector<uint8_t> d(n);
    for (std::size_t i = 0; i < n; ++i) d[i] = static_cast<uint8_t>((i / 7 + seed * 13) & 0xFF);
    return d;
}

void TestRoundTrip() {
    std::cout << "[1] stored e deflate voltam idênticos..." << std::endl;
    const auto big = Payload(5000, 1);
    const auto file = BuildZip({{"mimetype", Bytes("application/x-krita-resourcebundle"), false},
                                {"brushes/a.gbr", big, true},
                                {"vazio.txt", {}, true}});
    ZipArchive zip;
    std::string error;
    assert(zip.Load(file, error));
    assert(zip.Entries().size() == 3);
    std::vector<uint8_t> out;
    assert(zip.Extract(*zip.Find("mimetype"), out, error));
    assert(std::string(out.begin(), out.end()) == "application/x-krita-resourcebundle");
    assert(zip.Extract(*zip.Find("brushes/a.gbr"), out, error) && out == big);
    assert(zip.Find("brushes/a.gbr")->compressed_size < big.size());
    assert(zip.Extract(*zip.Find("vazio.txt"), out, error) && out.empty());
    assert(zip.Find("nao/existe") == nullptr);
}

void TestRefusals() {
    std::cout << "[2] CRC errado, criptografado, zip64, bomba e não-zip: recusados..." << std::endl;
    std::string error;
    std::vector<uint8_t> out;

    auto bad_crc = BuildZip({{"x", Payload(64, 2), false}});
    bad_crc[30 + 1 + 5] ^= 0xFF;   // um byte dos dados crus (depois do cabeçalho local + nome "x")
    ZipArchive zip;
    assert(zip.Load(bad_crc, error));
    assert(!zip.Extract(zip.Entries()[0], out, error) && error.find("CRC") != std::string::npos);

    FileSpec locked{"segredo", Payload(10, 3), false, 0x0001};
    assert(zip.Load(BuildZip({locked}), error));
    assert(zip.Entries()[0].encrypted);
    assert(!zip.Extract(zip.Entries()[0], out, error) && error.find("criptografada") != std::string::npos);

    auto zip64 = BuildZip({{"y", Payload(10, 4), false}});
    zip64[zip64.size() - 22 + 10] = 0xFF;   // total de entradas = 0xFFFF
    zip64[zip64.size() - 22 + 11] = 0xFF;
    assert(!zip.Load(zip64, error) && error.find("Zip64") != std::string::npos);

    // Bomba: o diretório central declara 100 bytes, o deflate produz 5000.
    auto bomb = BuildZip({{"b", Payload(5000, 5), true}});
    const std::size_t dir = bomb.size() - 22 - (46 + 1);
    bomb[dir + 24] = 100;
    bomb[dir + 25] = 0;
    assert(zip.Load(bomb, error));
    assert(zip.Entries()[0].uncompressed_size == 100);
    assert(!zip.Extract(zip.Entries()[0], out, error) && out.empty());

    const std::vector<uint8_t> not_zip = Bytes("isto nao e um zip, so texto comum");
    assert(!zip.Load(not_zip, error) && !error.empty());
}

void TestTruncationAndFlips() {
    std::cout << "[3] todo prefixo e bytes trocados terminam sem crash..." << std::endl;
    const auto file = BuildZip({{"a", Payload(300, 6), true}, {"b/c.kpp", Payload(90, 7), false}});
    std::string error;
    std::vector<uint8_t> out;
    for (std::size_t n = 0; n < file.size(); ++n) {
        ZipArchive zip;
        if (zip.Load(std::vector<uint8_t>(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(n)), error)) {
            for (const ZipEntry& e : zip.Entries()) zip.Extract(e, out, error);
        }
    }
    uint32_t state = 4242;
    for (int round = 0; round < 3000; ++round) {
        std::vector<uint8_t> copy = file;
        for (int k = 0; k < 3; ++k) {
            state = state * 1664525u + 1013904223u;
            copy[(state >> 8) % copy.size()] = static_cast<uint8_t>(state >> 24);
        }
        ZipArchive zip;
        if (zip.Load(copy, error)) {
            for (const ZipEntry& e : zip.Entries()) {
                if (zip.Extract(e, out, error)) assert(out.size() == e.uncompressed_size);
            }
        }
    }
}

} // namespace

int main(int, char**) {
    TestRoundTrip();
    TestRefusals();
    TestTruncationAndFlips();
    std::cout << "[PASS] ZipReader: all 3 checks passed." << std::endl;
    return 0;
}
