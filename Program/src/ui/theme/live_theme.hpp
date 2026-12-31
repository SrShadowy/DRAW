#pragma once

// O que se pinta fora da folha de estilos da janela e precisa acompanhar a troca de tema com o
// programa aberto: estilos próprios de um widget, ícones desenhados e listas refeitas.

#include <QColor>
#include <QIcon>
#include <QObject>
#include <QString>
#include <functional>

class QWidget;

namespace Draw {

struct ThemeSpec;

class ThemeNotifier : public QObject {
    Q_OBJECT

public:
    [[nodiscard]] static ThemeNotifier& Instance();

signals:
    void changed();
};

namespace LiveTheme {

// Avisa todos; quem chama é o Theme, depois de trocar as folhas de estilo das janelas.
void NotifyChanged();
// Roda `refresh` a cada troca de tema, enquanto `owner` existir.
void OnChange(QObject& owner, std::function<void()> refresh);
// Aplica agora e de novo a cada troca. Chamar outra vez para o mesmo widget substitui o anterior.
void Style(QWidget& widget, std::function<QString()> build);
// Ícone que se desenha com as cores do tema do momento, onde quer que já esteja posto.
[[nodiscard]] QIcon Icon(std::function<QIcon()> draw);

[[nodiscard]] bool IsLight();
[[nodiscard]] bool IsLight(const ThemeSpec& spec);
// Texto forte sobre fundo só tingido (item de menu, linha escolhida): o branco some nele no claro.
[[nodiscard]] QString TextOnSoftFill(const ThemeSpec& spec);
// Cor pensada para fundo escuro; no tema claro, a equivalente que se lê sobre fundo claro.
[[nodiscard]] QColor Tone(const QColor& on_dark);

} // namespace LiveTheme

} // namespace Draw
