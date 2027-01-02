#include "psd_descriptor.hpp"

#include <algorithm>

namespace Draw {

namespace {

constexpr size_t kTagBytes = 4;
constexpr size_t kUtf16UnitBytes = 2;
// Arquivo é entrada não confiável: a árvore de uma camada real tem umas centenas de nós e meia dúzia de andares.
constexpr int kMaxDepth = 12;
constexpr size_t kMaxNodes = 8192;

bool ReadTag(BigEndianCursor& cur, std::string& out) {
    out.resize(kTagBytes);
    return cur.Bytes(reinterpret_cast<uint8_t*>(out.data()), kTagBytes);
}

// Chave: o tamanho e o texto; tamanho zero quer dizer quatro letras.
bool ReadKey(BigEndianCursor& cur, std::string& out) {
    uint32_t length = 0;
    if (!cur.U32(length)) {
        return false;
    }
    if (length == 0) {
        return ReadTag(cur, out);
    }
    if (length > cur.Remaining()) {
        return false;
    }
    out.resize(length);
    return cur.Bytes(reinterpret_cast<uint8_t*>(out.data()), length);
}

bool SkipUnicodeText(BigEndianCursor& cur) {
    uint32_t units = 0;
    return cur.U32(units) && units <= cur.Remaining() / kUtf16UnitBytes && cur.Skip(size_t{units} * kUtf16UnitBytes);
}

class Reader {
public:
    explicit Reader(BigEndianCursor& cur) : cur_(cur) {}

    bool Object(PsdDescriptorValue& out, int depth) {
        std::string class_id;
        uint32_t count = 0;
        if (depth > kMaxDepth || !SkipUnicodeText(cur_) || !ReadKey(cur_, class_id) || !cur_.U32(count)) {
            return false;
        }
        for (uint32_t i = 0; i < count; ++i) {
            PsdDescriptorValue item;
            if (!ReadKey(cur_, item.key) || !Value(item, depth)) {
                return false;
            }
            out.items.push_back(std::move(item));
        }
        return true;
    }

private:
    bool List(PsdDescriptorValue& out, int depth) {
        uint32_t count = 0;
        if (depth > kMaxDepth || !cur_.U32(count)) {
            return false;
        }
        for (uint32_t i = 0; i < count; ++i) {
            PsdDescriptorValue item;
            if (!Value(item, depth)) {
                return false;
            }
            out.items.push_back(std::move(item));
        }
        return true;
    }

    bool Value(PsdDescriptorValue& out, int depth) {
        if (++nodes_ > kMaxNodes || !ReadTag(cur_, out.type)) {
            return false;
        }
        if (out.type == "Objc" || out.type == "GlbO") {
            return Object(out, depth + 1);
        }
        if (out.type == "VlLs") {
            return List(out, depth + 1);
        }
        if (out.type == "doub") {
            return cur_.F64(out.number);
        }
        if (out.type == "UntF") {
            return cur_.Skip(kTagBytes) && cur_.F64(out.number);   // a unidade não muda o que o DRAW faz
        }
        if (out.type == "long") {
            int32_t value = 0;
            const bool read = cur_.I32(value);
            out.number = value;
            return read;
        }
        if (out.type == "bool") {
            uint8_t value = 0;
            const bool read = cur_.U8(value);
            out.number = value != 0 ? 1 : 0;
            return read;
        }
        if (out.type == "enum") {
            std::string enum_type;
            return ReadKey(cur_, enum_type) && ReadKey(cur_, out.token);
        }
        if (out.type == "TEXT") {
            return SkipUnicodeText(cur_);
        }
        if (out.type == "tdta") {
            uint32_t length = 0;
            return cur_.U32(length) && cur_.Skip(length);
        }
        return false;
    }

    BigEndianCursor& cur_;
    size_t nodes_ = 0;
};

} // namespace

const PsdDescriptorValue* PsdDescriptorValue::Find(std::string_view name) const noexcept {
    const auto it = std::find_if(items.begin(), items.end(), [name](const auto& item) { return item.key == name; });
    return it == items.end() ? nullptr : &*it;
}

double PsdDescriptorValue::NumberOf(std::string_view name, double fallback) const noexcept {
    const PsdDescriptorValue* item = Find(name);
    return item ? item->number : fallback;
}

std::string_view PsdDescriptorValue::TokenOf(std::string_view name) const noexcept {
    const PsdDescriptorValue* item = Find(name);
    return item ? std::string_view(item->token) : std::string_view();
}

bool ReadPsdDescriptor(BigEndianCursor& cur, PsdDescriptorValue& out) {
    out.type = "Objc";
    return Reader(cur).Object(out, 0);
}

void PsdWriteKey(BigEndianWriter& out, std::string_view key) {
    if (key.size() == kTagBytes) {
        out.U32(0);
        out.Tag(key);
        return;
    }
    out.U32(static_cast<uint32_t>(key.size()));
    out.Bytes(reinterpret_cast<const uint8_t*>(key.data()), key.size());
}

void PsdWriteObjectHead(BigEndianWriter& out, std::string_view class_id, uint32_t count) {
    out.U32(1);   // nome vazio: só o terminador
    out.U16(0);
    PsdWriteKey(out, class_id);
    out.U32(count);
}

void PsdWriteBool(BigEndianWriter& out, std::string_view key, bool value) {
    PsdWriteKey(out, key);
    out.Tag("bool");
    out.U8(value ? 1 : 0);
}

void PsdWriteEnum(BigEndianWriter& out, std::string_view key, std::string_view type, std::string_view value) {
    PsdWriteKey(out, key);
    out.Tag("enum");
    PsdWriteKey(out, type);
    PsdWriteKey(out, value);
}

void PsdWriteUnit(BigEndianWriter& out, std::string_view key, std::string_view unit, double value) {
    PsdWriteKey(out, key);
    out.Tag("UntF");
    out.Tag(unit);
    out.F64(value);
}

void PsdWriteDouble(BigEndianWriter& out, std::string_view key, double value) {
    PsdWriteKey(out, key);
    out.Tag("doub");
    out.F64(value);
}

} // namespace Draw
