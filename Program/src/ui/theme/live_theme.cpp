#include "live_theme.hpp"

#include "theme.hpp"
#include <QIconEngine>
#include <QPainter>
#include <QWidget>
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

constexpr char kFollowerName[] = "themeStyleFollower";
constexpr float kHalf = 0.5F;
constexpr float kGrayBelowSaturation = 0.35F;   // abaixo disto é cinza de contorno ou de fundo
constexpr float kNearWhite = 0.85F;             // tão clara que a saturação já não se vê
constexpr float kColorOnLight = 0.40F;          // cor viva: escura o bastante para se ler no claro

// Desenha só quando alguém pinta, e de novo se o tema mudou desde a última vez.
class LiveIconEngine : public QIconEngine {
public:
    explicit LiveIconEngine(std::function<QIcon()> draw) : draw_(std::move(draw)) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        // Não o paint do QIcon: ele alinharia pela segunda vez, e o desenho andaria 1 px.
        painter->drawPixmap(rect, Ready().pixmap(rect.size(), painter->device()->devicePixelRatioF(), mode, state));
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return Ready().pixmap(size, mode, state);
    }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        return Ready().pixmap(size / scale, scale, mode, state);
    }
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return Ready().actualSize(size, mode, state);
    }
    QIconEngine* clone() const override { return new LiveIconEngine(draw_); }

private:
    const QIcon& Ready() {
        if (icon_.isNull() || revision_ != Theme::Revision()) {
            icon_ = draw_();
            revision_ = Theme::Revision();
        }
        return icon_;
    }

    std::function<QIcon()> draw_;
    QIcon icon_;
    quint64 revision_ = 0;
};

} // namespace

ThemeNotifier& ThemeNotifier::Instance() {
    static ThemeNotifier notifier;
    return notifier;
}

void LiveTheme::NotifyChanged() {
    emit ThemeNotifier::Instance().changed();
}

void LiveTheme::OnChange(QObject& owner, std::function<void()> refresh) {
    QObject::connect(&ThemeNotifier::Instance(), &ThemeNotifier::changed, &owner, std::move(refresh));
}

void LiveTheme::Style(QWidget& widget, std::function<QString()> build) {
    const QString name = QLatin1String(kFollowerName);
    delete widget.findChild<QObject*>(name, Qt::FindDirectChildrenOnly);
    auto* follower = new QObject(&widget);
    follower->setObjectName(name);
    widget.setStyleSheet(build());
    OnChange(*follower, [&widget, build = std::move(build)]() { widget.setStyleSheet(build()); });
}

QIcon LiveTheme::Icon(std::function<QIcon()> draw) {
    return QIcon(new LiveIconEngine(std::move(draw)));
}

bool LiveTheme::IsLight() {
    return IsLight(Theme::Active());
}

bool LiveTheme::IsLight(const ThemeSpec& spec) {
    return QColor(spec.colors.surface.window).lightnessF() > kHalf;
}

QString LiveTheme::TextOnSoftFill(const ThemeSpec& spec) {
    // Com destaque claro (amarelo), o texto dos botões é escuro e também sumiria no fundo escuro.
    const bool dark_ink = QColor(spec.colors.text.on_accent).lightnessF() < kHalf;
    return IsLight(spec) || dark_ink ? spec.colors.text.bright : spec.colors.text.on_accent;
}

QColor LiveTheme::Tone(const QColor& on_dark) {
    if (!IsLight()) {
        return on_dark;
    }
    const float lightness = on_dark.lightnessF();
    const bool gray = on_dark.hslSaturationF() < kGrayBelowSaturation || lightness > kNearWhite;
    const float turned = gray ? 1.0F - lightness : std::min(lightness, kColorOnLight);
    return QColor::fromHslF(std::max(0.0F, on_dark.hslHueF()), on_dark.hslSaturationF(), turned, on_dark.alphaF());
}

} // namespace Draw
