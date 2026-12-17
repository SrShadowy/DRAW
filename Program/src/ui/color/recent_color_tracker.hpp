#pragma once

#include "../../core/base/types.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <optional>

namespace Draw {

class UserSettingsStore;

// A cor escolhida na roda, nos sliders, no hexadecimal ou pelo teclado entra nas recentes quando a
// mão para por este tempo (arrastar não anota cada tom do caminho).
inline constexpr int kRecentColorPauseMs = 250;
// Cor que ficou escolhida por este tempo fica nas recentes mesmo sem pintar com ela.
inline constexpr int kRecentColorKeptMs = 2000;

// Decide quais cores entram nas recentes. Quem acerta a cor aos poucos faz várias escolhas seguidas:
// só a última fica, até a pessoa pintar com ela (Used) ou parar nela (kRecentColorKeptMs). Cor que
// já está na lista não muda de lugar.
class RecentColorTracker : public QObject {
    Q_OBJECT

public:
    explicit RecentColorTracker(UserSettingsStore& store, QObject* parent = nullptr);

    // A cor ativa mudou num seletor; pode vir a cada passo de um arrasto.
    void Adjust(Color32 color);
    // Escolha pontual (conta-gotas, amostra, imagem de referência): vai para a frente e fica.
    void Pick(Color32 color);
    // O documento mudou com esta cor ativa.
    void Used(Color32 color);

private:
    void Record(Color32 color);
    [[nodiscard]] bool Listed(Color32 color) const;

    UserSettingsStore& store_;
    QTimer pause_;
    Color32 pending_;                  // a cor à espera da pausa
    std::optional<Color32> trial_;     // anotada, mas a próxima escolha ainda pode substituir
    QElapsedTimer trial_age_;
};

} // namespace Draw
