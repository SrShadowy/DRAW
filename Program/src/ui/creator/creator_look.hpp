#pragma once

// O visual do Criador: cores fixas (o tema que está sendo editado pode estar ilegível) e os controles
// que o Qt não traz prontos.

#include <QAbstractButton>
#include <QStringList>
#include <QWidget>

class QButtonGroup;

namespace Draw::Creator {

namespace Look {
inline constexpr char kBar[] = "#17181A";
inline constexpr char kPanel[] = "#1E1F22";
inline constexpr char kRaised[] = "#2B2D31";
inline constexpr char kLine[] = "#383A40";
inline constexpr char kInk[] = "#F1F2F4";
inline constexpr char kInk2[] = "#A8ACB4";
inline constexpr char kAccent[] = "#4669F0";
inline constexpr char kSoft[] = "#2A3458";
inline constexpr char kSoftInk[] = "#B4C4FF";
inline constexpr char kDesk[] = "#2A2B2E";
inline constexpr char kWarning[] = "#E0A021";
inline constexpr char kDanger[] = "#FF9087";
inline constexpr char kGood[] = "#B4EE52";
} // namespace Look

[[nodiscard]] QString CreatorStyle();
// Escurece o fundo de um pedaço do Criador ("bar" ou "panel") sem alcançar o DRAW dentro dele.
void Dress(QWidget& part, const char* background);

// Opções lado a lado numa pílula; uma só escolhida.
class Segmented : public QWidget {
    Q_OBJECT

public:
    explicit Segmented(const QStringList& options, QWidget* parent, bool compact = false);
    void SetCurrent(int index);   // não emite
    [[nodiscard]] int Current() const;
    void Pick(int index);         // como um clique
    void SetHint(int index, const QString& hint);
    void SetText(int index, const QString& text);

signals:
    void picked(int index);

private:
    QButtonGroup* group_ = nullptr;
};

class Switch : public QAbstractButton {
public:
    explicit Switch(QWidget* parent);
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
};

// Bolinha de cor; com cor vazia, o arco-íris de "outra cor".
class Swatch : public QAbstractButton {
public:
    Swatch(const QColor& color, const QString& name, QWidget* parent);
    [[nodiscard]] const QColor& Color() const noexcept { return color_; }
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor color_;
};

} // namespace Draw::Creator
