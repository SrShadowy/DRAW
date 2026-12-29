#pragma once

#include <cstddef>
#include <string>

namespace Draw {

inline constexpr std::size_t kLibraryAssetFileStemMaxChars = 64;

// Id novo para um recurso da biblioteca (textura, referência): o nome, para se reconhecer o arquivo na
// pasta, e um sorteio. Só o nome não serve: a "Papel" de duas pessoas não é a mesma textura.
[[nodiscard]] std::string NewLibraryAssetId(const std::string& name);

// Nome de arquivo seguro para um id qualquer (também os que vêm de fora). Quando algo do id não cabe
// no nome (acento, espaço, maiúscula), leva o CRC do id: dois ids diferentes nunca caem no mesmo arquivo.
[[nodiscard]] std::string LibraryAssetFileName(const std::string& id, const std::string& extension);

} // namespace Draw
