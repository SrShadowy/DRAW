# Monocypher 4.0.3 (BSD-2-Clause ou CC0-1.0), sem alteração: criptografia da sala do Draw Coop.
# Origem: https://monocypher.org/download/monocypher-4.0.3.tar.gz
# SHA-512 do pacote: 40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d5402
#                    51ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965
# monocypher-ed25519 entra só pelo SHA-512, que o CPace pede.
add_library(monocypher STATIC monocypher.c monocypher-ed25519.c)
set_target_properties(monocypher PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_include_directories(monocypher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
