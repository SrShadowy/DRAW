#pragma once
// Monta arquivos .abr sintéticos segundo specs/05_ABR_BRUSH_FORMAT.md (big-endian), para os testes
// test_abr_reader e test_abr_import. Nenhum .abr real é usado.

#include <cstdint>
#include <string>
#include <vector>

namespace AbrTest {

struct Bytes {
    std::vector<uint8_t> b;

    void U8(uint32_t v) { b.push_back(static_cast<uint8_t>(v)); }
    void U16(uint32_t v) {
        U8(v >> 8);
        U8(v);
    }
    void U32(uint32_t v) {
        U16(v >> 16);
        U16(v);
    }
    void I32(int32_t v) { U32(static_cast<uint32_t>(v)); }
    void Raw(const std::vector<uint8_t>& data) { b.insert(b.end(), data.begin(), data.end()); }
    void Text(const char* s) {
        while (*s) U8(static_cast<uint8_t>(*s++));
    }
    void Zeros(std::size_t n) { b.insert(b.end(), n, 0); }
};

enum class Encoding { Raw8, PackBits8, Raw16 };

struct TipSpec {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> mask;
    Encoding encoding = Encoding::Raw8;
    uint16_t spacing = 0;                // v1/v2
    std::vector<uint16_t> name_units;    // v2: UTF-16 sem o NUL (o builder acrescenta)
};

// Padrão com corridas (bom para PackBits) e trechos variados (literais).
inline std::vector<uint8_t> PatternMask(int w, int h, int seed) {
    std::vector<uint8_t> mask(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const bool run = x < w / 2;
            const int value = run ? (seed * 31 + y * 7) : (x * 37 + y * 11 + seed);
            mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                static_cast<uint8_t>(value & 0xFF);
        }
    }
    return mask;
}

inline TipSpec MakeTip(int w, int h, int seed, Encoding encoding) {
    TipSpec tip;
    tip.width = w;
    tip.height = h;
    tip.mask = PatternMask(w, h, seed);
    tip.encoding = encoding;
    return tip;
}

// PackBits de referência: corridas >= 3 viram repetição, o resto literais de até 128.
inline std::vector<uint8_t> PackBitsRow(const uint8_t* row, int width) {
    std::vector<uint8_t> out;
    int i = 0;
    while (i < width) {
        int run = 1;
        while (i + run < width && run < 128 && row[i + run] == row[i]) ++run;
        if (run >= 3) {
            out.push_back(static_cast<uint8_t>(257 - run));
            out.push_back(row[i]);
            i += run;
            continue;
        }
        int lit = 0;
        while (i + lit < width && lit < 128) {
            const int left = width - (i + lit);
            if (left >= 3 && row[i + lit] == row[i + lit + 1] && row[i + lit] == row[i + lit + 2]) break;
            ++lit;
        }
        out.push_back(static_cast<uint8_t>(lit - 1));
        out.insert(out.end(), row + i, row + i + lit);
        i += lit;
    }
    return out;
}

// §6: bounds + depth + compressão + dados.
inline void AppendSample(Bytes& out, const TipSpec& tip) {
    out.I32(0);
    out.I32(0);
    out.I32(tip.height);
    out.I32(tip.width);
    out.U16(tip.encoding == Encoding::Raw16 ? 16 : 8);
    out.U8(tip.encoding == Encoding::PackBits8 ? 1 : 0);
    if (tip.encoding == Encoding::Raw8) {
        out.Raw(tip.mask);
    } else if (tip.encoding == Encoding::Raw16) {
        for (uint8_t v : tip.mask) {
            const uint32_t wide = uint32_t{v} * 257;   // 255 -> 65535
            out.U8(wide & 0xFF);                       // [não verificado] little-endian, como o GIMP
            out.U8(wide >> 8);
        }
    } else {
        std::vector<std::vector<uint8_t>> rows;
        for (int y = 0; y < tip.height; ++y) {
            rows.push_back(PackBitsRow(tip.mask.data() + static_cast<std::size_t>(y) * tip.width, tip.width));
            out.U16(static_cast<uint32_t>(rows.back().size()));
        }
        for (const auto& row : rows) out.Raw(row);
    }
}

inline std::vector<uint8_t> SampledV12Body(uint16_t version, const TipSpec& tip) {
    Bytes body;
    body.U32(0);   // misc
    body.U16(tip.spacing);
    if (version == 2) {
        body.U32(static_cast<uint32_t>(tip.name_units.size() + 1));
        for (uint16_t unit : tip.name_units) body.U16(unit);
        body.U16(0);
    }
    body.U8(1);      // antialias
    body.Zeros(8);   // bounds curtos
    AppendSample(body, tip);
    return body.b;
}

struct V12Record {
    uint16_t type = 2;   // 1 = computado
    TipSpec tip;
    std::size_t computed_bytes = 14;
};

inline std::vector<uint8_t> BuildV12(uint16_t version, const std::vector<V12Record>& records) {
    Bytes out;
    out.U16(version);
    out.U16(static_cast<uint32_t>(records.size()));
    for (const V12Record& rec : records) {
        const std::vector<uint8_t> body =
            rec.type == 2 ? SampledV12Body(version, rec.tip) : std::vector<uint8_t>(rec.computed_bytes, 0x5A);
        out.U16(rec.type);
        out.U32(static_cast<uint32_t>(body.size()));
        out.Raw(body);
    }
    return out.b;
}

// §5: uma seção "desc" de enfeite antes da "samp", amostras alinhadas a 4.
inline std::vector<uint8_t> BuildV6(uint16_t version, uint16_t subversion, const std::vector<TipSpec>& tips) {
    Bytes samp;
    for (const TipSpec& tip : tips) {
        Bytes sample;
        sample.U8(36);
        sample.Text("0123456789abcdef0123456789abcdef0123");
        sample.Zeros(subversion == 1 ? 10 : 264);
        AppendSample(sample, tip);
        samp.U32(static_cast<uint32_t>(sample.b.size()));
        samp.Raw(sample.b);
        while (samp.b.size() % 4 != 0) samp.U8(0);
    }
    Bytes out;
    out.U16(version);
    out.U16(subversion);
    out.Text("8BIMdesc");
    out.U32(12);
    out.Zeros(12);
    out.Text("8BIMsamp");
    out.U32(static_cast<uint32_t>(samp.b.size()));
    out.Raw(samp.b);
    return out.b;
}

} // namespace AbrTest
