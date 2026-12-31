#pragma once

// Ícones de traço das peças, desenhados na cor do texto do tema. O botão redesenha o dele sozinho
// quando o tema muda.

#include <QColor>
#include <QIcon>
#include <QString>
#include <QToolButton>

namespace Draw::Zones {

inline constexpr int kPieceIconPx = 18;

// Vazio quando não há desenho para `name` (id de peça, ou "refazer", "girar-esq", "girar-dir",
// "virar", "tirar").
[[nodiscard]] QIcon PieceIcon(const QString& name, const QColor& ink, int size = kPieceIconPx);

class PieceButton : public QToolButton {
public:
    PieceButton(const QString& icon, const QString& text, const QString& hint, QWidget* parent);

protected:
    void changeEvent(QEvent* event) override;

private:
    void Paint();

    QString icon_;
};

} // namespace Draw::Zones
