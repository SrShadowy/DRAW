#pragma once

#include "stroke_point.hpp"

namespace Draw {

// Níveis do Estabilizador: 0 (Desligado), 1 a 15, e S-1 a S-7
enum class StabilizerLevel : int32_t {
    Off = 0,
    L1 = 1, L2, L3, L4, L5, L6, L7, L8, L9, L10, L11, L12, L13, L14, L15 = 15,
    S1 = 16, S2 = 17, S3 = 18, S4 = 19, S5 = 20, S6 = 21, S7 = 22
};

class Stabilizer {
public:
    explicit Stabilizer(StabilizerLevel level = StabilizerLevel::L5) noexcept;
    ~Stabilizer() noexcept = default;

    void SetLevel(StabilizerLevel level) noexcept;
    [[nodiscard]] StabilizerLevel Level() const noexcept { return level_; }

    void Reset() noexcept;

    // Registra a coordenada bruta reportada pelo hardware (mouse/stylus)
    void PushRawPoint(const StrokePoint& raw_pt) noexcept;

    // Avança a posição estabilizada em direção ao cursor baseado no delta de tempo
    // Retorna true se a ponta se moveu e gerou nova coordenada para dabs
    bool StepTowardsTarget(StrokePoint& out_pt) noexcept;

    // Verifica se ainda há distância pendente para alcançar o cursor final
    [[nodiscard]] bool HasPendingDistance() const noexcept;
    // Força passo de aproximação ao finalizar o traço
    [[nodiscard]] StrokePoint FlushStep() noexcept;

    [[nodiscard]] StrokePoint CurrentPoint() const noexcept { return current_pos_; }
    [[nodiscard]] StrokePoint RawTarget() const noexcept { return raw_target_; }

private:
    StabilizerLevel level_ = StabilizerLevel::L5;
    double tau_seconds_ = 0.074;

    bool is_first_point_ = true;
    StrokePoint current_pos_;
    StrokePoint raw_target_;
    double last_timestamp_ = 0.0;

    void RecalculateFactor() noexcept;
};

} // namespace Draw
