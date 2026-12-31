#include "creator_color_page.hpp"
#include "ui_creator_color_page.h"

#include "../common/border_rect.hpp"
#include "../common/ui_text.hpp"
#include "creator_controls.hpp"
#include "creator_look.hpp"
#include "../preferences/theme_editor_page.hpp"
#include "../theme/theme_storage.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/theme_shades.hpp"
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QPainter>
#include <QSignalBlocker>
#include <QToolButton>

namespace Draw::Creator {

using namespace Draw::Zones;

namespace {

constexpr QSize kThemeCard(84, 54);
constexpr int kThemeColumns = 3;
constexpr QSize kAllColorsDialog(560, 640);
constexpr int kPercent = 100;
constexpr int kMinLightnessPercent = 4;    // nos extremos o texto não teria com que contrastar
constexpr int kMaxLightnessPercent = 96;
constexpr float kTintSaturation = 0.18f;
constexpr float kNeutralSaturation = 0.03f;
constexpr float kSwatchSaturation = 1.4f;  // a amostra é mais viva do que o fundo que ela aplica
constexpr float kSwatchLightness = 0.38f;
constexpr float kDefaultLightness = 0.12f;
constexpr float kNoHue = -1.0f;

// Amostra de um tema: janela, painel, texto e botão de ação.
QIcon ThemeCard(const Draw::ThemeSpec& theme) {
    constexpr double kSharp = 2;
    QPixmap picture(kThemeCard * kSharp);
    picture.setDevicePixelRatio(kSharp);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(Look::kLine), 1));
    painter.setBrush(QColor(theme.colors.surface.window));
    const QRectF whole = BorderRect(QRectF(QPointF(), kThemeCard));
    painter.drawRoundedRect(whole, 6, 6);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(theme.colors.surface.deep));
    painter.drawRect(QRectF(14, 11, 34, whole.height() - 11));
    painter.setBrush(QColor(theme.colors.brand.primary_soft_bg));
    painter.drawEllipse(QRectF(4, 15, 7, 7));
    const auto bar = [&](double y, double height, const QString& color) {
        painter.setBrush(QColor(color));
        painter.drawRoundedRect(QRectF(54, y, 24, height), height / 2, height / 2);
    };
    bar(16, 6, theme.colors.surface.control);
    bar(27, 2, theme.colors.text.primary);
    bar(38, 8, theme.colors.brand.primary_action);
    painter.end();
    return QIcon(picture);
}

} // namespace

ColorPage::ColorPage(Model& model, QWidget* parent)
    : QWidget(parent), model_(model), ui_(std::make_unique<Ui::CreatorColorPage>()) {
    ui_->setupUi(this);
    AddThemes();
    AddAccents();
    AddTints();
    BindLightness();
    connect(ui_->allColors, &QPushButton::clicked, this, &ColorPage::EditAllColors);
    connect(&model_, &Model::changed, this, &ColorPage::ShowReadable);
    ShowReadable();
    OfferColorsToDraw();
}

ColorPage::~ColorPage() = default;

void ColorPage::AddThemes() {
    int index = 0;
    for (const ThemePreset& preset : ThemePresetList()) {
        ThemeChoice choice;
        choice.preset = QString::fromLatin1(preset.key);
        QToolButton* card = MakeCard(UiText::tr(preset.name), ThemeCard(BuildTheme(choice)), kThemeCard, this);
        const auto show = [this, card, key = choice.preset]() {
            card->setChecked(model_.Spec().theme.preset == key && model_.Spec().theme.custom.isEmpty());
        };
        connect(card, &QToolButton::clicked, this, [this, show, key = choice.preset]() {
            model_.Edit([&](InterfaceSpec& s) {
                s.theme.preset = key;
                s.theme.accent.clear();
                s.theme.background.clear();
                s.theme.custom.clear();
            });
            show();
        });
        connect(&model_, &Model::changed, card, show);
        show();
        ui_->themes->addWidget(card, index / kThemeColumns, index % kThemeColumns);
        ++index;
    }
}

void ColorPage::AddAccents() {
    const std::pair<const char*, const char*> colors[] = {
        {"#4669F0", QT_TRANSLATE_NOOP("Draw::UiText", "Azul")}, {"#0F766E", QT_TRANSLATE_NOOP("Draw::UiText", "Verde-água")}, {"#15803D", QT_TRANSLATE_NOOP("Draw::UiText", "Verde")}, {"#B45309", QT_TRANSLATE_NOOP("Draw::UiText", "Âmbar")},
        {"#C2410C", QT_TRANSLATE_NOOP("Draw::UiText", "Laranja")}, {"#BE185D", QT_TRANSLATE_NOOP("Draw::UiText", "Rosa")}, {"#7C3AED", QT_TRANSLATE_NOOP("Draw::UiText", "Roxo")}, {"#475569", QT_TRANSLATE_NOOP("Draw::UiText", "Cinza")}, {"", QT_TRANSLATE_NOOP("Draw::UiText", "Outra cor…")}};
    for (const auto& [code, name] : colors) {
        const QString color = QString::fromLatin1(code);
        auto* swatch = new Swatch(color.isEmpty() ? QColor() : QColor(color), UiText::tr(name), this);
        const auto show = [this, swatch, color]() {
            const ThemeChoice& theme = model_.Spec().theme;
            // Sem escolha própria, marca a do tema.
            const QColor now = theme.accent.isEmpty() ? FindPreset(theme.preset).accent : QColor(theme.accent);
            swatch->setChecked(!color.isEmpty() && now == QColor(color));
        };
        connect(swatch, &QAbstractButton::clicked, this, [this, color, show]() {
            if (color.isEmpty()) {
                PickAccent();
            } else {
                model_.Edit([&](InterfaceSpec& s) {
                    s.theme.accent = color;
                    s.theme.custom.clear();
                });
            }
            show();
        });
        connect(&model_, &Model::changed, swatch, show);
        show();
        ui_->accents->addWidget(swatch);
    }
    ui_->accents->addStretch(1);
}

void ColorPage::AddTints() {
    const std::pair<float, const char*> tints[] = {{kNoHue, QT_TRANSLATE_NOOP("Draw::UiText", "Neutro")}, {0.61f, QT_TRANSLATE_NOOP("Draw::UiText", "Azulado")}, {0.42f, QT_TRANSLATE_NOOP("Draw::UiText", "Esverdeado")},
                                                    {0.75f, QT_TRANSLATE_NOOP("Draw::UiText", "Arroxeado")}, {0.97f, QT_TRANSLATE_NOOP("Draw::UiText", "Avermelhado")}, {0.11f, QT_TRANSLATE_NOOP("Draw::UiText", "Amarelado")}};
    for (const auto& [tint, name] : tints) {
        const float saturation = tint < 0 ? kNeutralSaturation : kTintSaturation;
        const float hue = std::max(0.0f, tint);
        const QColor sample = QColor::fromHslF(hue, saturation * kSwatchSaturation, kSwatchLightness);
        auto* swatch = new Swatch(sample, UiText::tr(name), this);
        swatch->setCheckable(false);
        connect(swatch, &QAbstractButton::clicked, this, [this, hue, saturation]() {
            const float lightness = Background().lightnessF();
            SetBackground(QColor::fromHslF(hue, saturation, lightness > 0 ? lightness : kDefaultLightness));
        });
        ui_->tints->addWidget(swatch);
    }
    ui_->tints->addStretch(1);
}

void ColorPage::BindLightness() {
    QSlider* slider = ui_->lightness;
    slider->setRange(kMinLightnessPercent, kMaxLightnessPercent);
    const auto show = [this, slider]() {
        const QSignalBlocker quiet(slider);
        slider->setValue(qRound(Background().lightnessF() * kPercent));
    };
    connect(slider, &QSlider::sliderPressed, &model_, &Model::BeginGesture);
    connect(slider, &QSlider::sliderReleased, &model_, &Model::EndGesture);
    connect(slider, &QSlider::valueChanged, this, [this](int value) {
        const QColor from = Background();
        SetBackground(QColor::fromHslF(std::max(0.0f, from.hslHueF()), from.hslSaturationF(), value / float(kPercent)));
    });
    connect(&model_, &Model::changed, slider, show);
    show();
}

QColor ColorPage::Background() const {
    return QColor(BuildTheme(model_.Spec().theme).colors.surface.window);
}

void ColorPage::SetBackground(const QColor& color) {
    model_.Edit([&](InterfaceSpec& s) {
        s.theme.background = color.name(QColor::HexRgb).toUpper();
        s.theme.custom.clear();
    });
}

void ColorPage::ShowReadable() {
    const bool good = FindWeakText(BuildTheme(model_.Spec().theme)).empty();
    ui_->readable->setText(
        good ? QStringLiteral("<span style='color:%1'>✓</span> ").arg(Look::kGood) + UiText::tr("Todos os textos estão fáceis de ler.")
             : QStringLiteral("<span style='color:%1'>●</span> ").arg(Look::kDanger) + UiText::tr("Há texto difícil de ler. Veja a Conferência."));
}

// A mesma opção de Preferências → Interface; o DRAW aberto a lê quando recebe o "Usar".
void ColorPage::OfferColorsToDraw() {
    ui_->colorsInDraw->setChecked(UsesInterfaceColors());
    connect(ui_->colorsInDraw, &QAbstractButton::toggled, this, [this](bool on) {
        QString error;
        if (!RememberInterfaceColors(on, &error)) {
            QMessageBox::warning(this, UiText::tr("Não deu para gravar"), error);
        }
    });
}

void ColorPage::PickAccent() {
    const QColor now(BuildTheme(model_.Spec().theme).colors.brand.primary_action);
    const QColor picked = QColorDialog::getColor(now, this, UiText::tr("Cor de destaque"));
    if (picked.isValid()) {
        model_.Edit([&](InterfaceSpec& s) {
            s.theme.accent = picked.name(QColor::HexRgb).toUpper();
            s.theme.custom.clear();
        });
    }
}

void ColorPage::EditAllColors() {
    QDialog dialog(this);
    dialog.setWindowTitle(UiText::tr("Todas as cores"));
    dialog.resize(kAllColorsDialog);
    auto* column = new QVBoxLayout(&dialog);
    auto* page = new Draw::ThemeEditorPage(BuildTheme(model_.Spec().theme), &dialog);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    column->addWidget(page, 1);
    column->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) {
        model_.Edit([&](InterfaceSpec& s) { s.theme.custom = Draw::ThemeStorage::Serialize(page->Current()); });
    }
}

} // namespace Draw::Creator
