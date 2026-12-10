#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// UTF-16 (unidades já na ordem do host) -> UTF-8. Para no primeiro NUL; surrogate solto vira U+FFFD.
[[nodiscard]] std::string Utf16ToUtf8(const std::vector<uint16_t>& units);
// Latin-1 (ISO 8859-1) -> UTF-8. Para no primeiro NUL.
[[nodiscard]] std::string Latin1ToUtf8(const std::string& bytes);

} // namespace Draw
