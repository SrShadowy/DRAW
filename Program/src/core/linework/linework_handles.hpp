#pragma once

#include "linework_model.hpp"
#include <cstddef>
#include <optional>

namespace Draw {

// Alças de curva de um nó: a direção e a força com que a linha chega nele e sai dele. A alça fica a um
// terço da derivada, como o ponto de controle de uma curva de Bézier cúbica.
enum class LineworkSide : uint8_t { In = 0, Out };

struct NodeHandles {
    std::optional<Vec2> in;    // posições no canvas; vazia onde a linha acaba e nos traços de retas
    std::optional<Vec2> out;
};

[[nodiscard]] NodeHandles HandlesOf(const LineworkStroke& stroke, size_t node);

// Põe a alça de um lado em `position`. `keep_smooth`: a do outro lado gira junto, com o comprimento dela.
void MoveHandle(LineworkStroke& stroke, size_t node, LineworkSide side, Vec2 position, bool keep_smooth);

// As duas alças de uma vez, uma de cada lado do nó, à mesma distância: a curva passa na direção de `out`.
void PullHandles(ControlNode& node, Vec2 out);

// A linha passa pelo nó sem quebrar. Ponta de traço aberto não tem o que quebrar.
[[nodiscard]] bool IsSmoothNode(const LineworkStroke& stroke, size_t node);

// Quina: cada lado aponta para o nó vizinho.
void MakeCorner(LineworkStroke& stroke, size_t node);

// A direção volta a sair dos nós vizinhos.
void MakeAutomatic(ControlNode& node) noexcept;

} // namespace Draw
