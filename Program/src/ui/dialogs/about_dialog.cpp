#include "about_dialog.hpp"
#include "ui_about_dialog.h"
#include "../theme/project/about_modal_theme.hpp"
#include "../common/ui_text.hpp"
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#ifdef _OPENMP
#include <omp.h>
#endif
#include <array>
#include <thread>

namespace Draw {

namespace {

constexpr int kSumiDialogWidth = 820;
constexpr int kSumiDialogHeight = 680;
constexpr int kSumiDoodleHeight = 130;

// A lista de nomes que o DRAW quase teve :D fique de lembrança.
struct RejectedName {
    const char* acronym;
    const char* meaning;
};
constexpr std::array kRejectedNames = {
    RejectedName{"RIP", "Raster Illustrator Program"},
    RejectedName{"POP", "Paint On Pixel"},
    RejectedName{"DOT", "Draw On Tablet"},
    RejectedName{"PAL", "Painting & Art Layers"},
    RejectedName{"TIP", "Tablet Inking Program"},
};
constexpr int kClicksToReveal = 5;

QPixmap RenderSumiDoodle(qreal dpr) {
    QPixmap pixmap = QPixmap(QStringLiteral(":/mascot/sumi-chibi.png"))
                         .scaledToHeight(qRound(kSumiDoodleHeight * dpr), Qt::SmoothTransformation);
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}


QString DetectSimdInfo() {
    QString active_simd;
#if defined(__AVX512F__)
    active_simd = "AVX-512";
#elif defined(__AVX2__)
    active_simd = "AVX2";
#elif defined(__AVX__)
    active_simd = "AVX";
#elif defined(__SSE4_2__)
    active_simd = "SSE4.2";
#elif defined(__SSE4_1__)
    active_simd = "SSE4.1";
#elif defined(__SSSE3__)
    active_simd = "SSSE3";
#elif defined(__SSE2__)
    active_simd = "SSE2 (x86-64)";
#elif defined(__ARM_NEON)
    active_simd = "ARM NEON";
#else
    active_simd = UiText::tr("x86-64 Padrão");
#endif

#if (defined(__i386__) || defined(__x86_64__)) && (defined(__GNUC__) || defined(__clang__))
    QString hw_simd;
    if (__builtin_cpu_supports("avx512f")) {
        hw_simd = "AVX-512";
    } else if (__builtin_cpu_supports("avx2")) {
        hw_simd = "AVX2";
    } else if (__builtin_cpu_supports("avx")) {
        hw_simd = "AVX";
    } else if (__builtin_cpu_supports("sse4.2")) {
        hw_simd = "SSE4.2";
    }

    if (!hw_simd.isEmpty() && hw_simd != active_simd && active_simd != "AVX2" && active_simd != "AVX-512") {
        active_simd += UiText::tr(" (Hardware: %1)").arg(hw_simd);
    }
#endif

    return active_simd;
}

QString DetectThreadInfo() {
#ifdef _OPENMP
    return UiText::tr(" • OpenMP (%1 threads)").arg(omp_get_max_threads());
#else
    const unsigned int hw = std::thread::hardware_concurrency();
    return UiText::tr(" • %1 threads").arg(hw > 0 ? static_cast<int>(hw) : 1);
#endif
}

} // namespace

QString AboutDialog::ResolveMascotPath(const QString& filename) {
    (void)filename;
    // Ainda sem arte da mascote: o preview do .ui fica fora das tres paginas por enquanto.
    return QString();
}

AboutDialog::AboutDialog(DialogType type, QWidget* parent)
    : QDialog(parent), ui(new Ui::AboutDialog) {
    ui->setupUi(this);
    ThemeProject::AboutModalTheme::Apply(this);
    connect(ui->btnClose, &QPushButton::clicked, this, &QDialog::accept);

    if (type == DialogType::Program) {
        SetupProgramUi();
    } else if (type == DialogType::Sumi) {
        SetupSumiUi();
    } else {
        SetupCreditsUi();
    }
}

AboutDialog::~AboutDialog() {
    delete ui;
}

void AboutDialog::SetupProgramUi() {
    setWindowTitle(UiText::tr("Sobre o DRAW"));
    setFixedSize(500, 360);

    const auto& m = Theme::Active().metrics.modal;
    ui->mainLayout->setContentsMargins(m.about_margin_h_px, m.about_margin_top_px,
                                       m.about_margin_h_px, m.about_margin_bottom_px);
    ui->mainLayout->setSpacing(m.about_spacing_px);
    ui->programLayout->setStretch(2, 1);

    ui->lblTitle->setStyleSheet(ThemeProject::AboutModalTheme::TitleLabelStyle());
    ui->lblVersion->setStyleSheet(ThemeProject::AboutModalTheme::VersionLabelStyle());
    ui->lblDescription->setStyleSheet(ThemeProject::AboutModalTheme::BodyLabelStyle());

    const QString platform_name = QGuiApplication::platformName();
    ui->lblVersion->setText(UiText::tr("Versão %1 (64-bit • %2 • Qt %3)")
                                .arg(QString::fromLatin1(DRAW_APP_VERSION),
                                     platform_name.isEmpty() ? "Desktop" : platform_name,
                                     qVersion()));
    ui->lblDescription->setText(UiText::tr(
        "Software de desenho e pintura digital projetado com foco em leveza, "
        "fluidez e estabilização precisa de traço.<br><br>"
        "<b>Principais Características:</b><br>"
        "• <b>Motor C++20 Puro:</b> Renderização SIMD %1%2.<br>"
        "• <b>Sparse Grid:</b> Memória dinâmica sob demanda em blocos de 256x256.<br>"
        "• <b>Compatibilidade Total:</b> Suporte nativo aos formatos .draw e .sai2.<br>"
        "• <b>Estabilizador de Traço:</b> Suavização exponencial suave e responsiva.<br>"
        "• <b>Mascote Oficial:</b> Sumi (墨).")
                                    .arg(DetectSimdInfo(), DetectThreadInfo()));
    ui->pages->setCurrentWidget(ui->programPage);
}

void AboutDialog::SetupSumiUi() {
    setWindowTitle(UiText::tr("Sobre a Sumi (Mascote Oficial)"));
    resize(kSumiDialogWidth, kSumiDialogHeight);

    const auto& m = Theme::Active().metrics.modal;
    ui->mainLayout->setContentsMargins(m.sumi_margin_px, m.sumi_margin_px,
                                       m.sumi_margin_px, m.sumi_margin_bottom_px);
    ui->mainLayout->setSpacing(m.sumi_spacing_px);
    ui->sumiLayout->setSpacing(m.sumi_spacing_px);
    ui->sumiLayout->setStretch(ui->sumiLayout->indexOf(ui->lblBio), 1);
    ui->lblDoodle->setPixmap(RenderSumiDoodle(devicePixelRatioF()));
    ui->lblDoodle->installEventFilter(this);

    ui->lblName->setStyleSheet(ThemeProject::AboutModalTheme::HeroNameLabelStyle());
    ui->lblSubtitle->setStyleSheet(ThemeProject::AboutModalTheme::SubtitleLabelStyle());
    ui->lblBio->setStyleSheet(ThemeProject::AboutModalTheme::BioLabelStyle());
    ui->lblBio->setText(
        UiText::tr("<b>Origem do Nome:</b><br>"
        "Em japonês, <i>Sumi</i> (墨) significa <b>tinta nanquim tradicional</b>, "
        "a raiz histórica da pintura <i>Sumi-ê</i> (墨絵) e da caligrafia clássica.<br><br>"
        "<b>Ficha Técnica Canônica:</b><br>"
        "• <b>Idade:</b> 29 anos<br>"
        "• <b>Altura:</b> 159 cm (silhueta compacta, feminina e curvilínea)<br>"
        "• <b>Profissão:</b> Ilustradora & Companheira Criativa Oficial do DRAW<br>"
        "• <b>Gosta de:</b> Desenhar, café quentinho, artes, pinups, splash arts e doces.<br>"
        "• <b>Personalidade:</b> Gentil, meiga, madura e espontânea — a presença carinhosa que apoia o artista dia e noite.<br>"
        "• <b>Estilo:</b> Suéter de gola alta creme aconchegante, avental de pintura bege clássico, saia plissada e presilha de ponta de pena/nanquim.<br><br>"
        "<i>\"Vamos criar algo incrível juntos?\"</i>"));
    ui->pages->setCurrentWidget(ui->sumiPage);
}

bool AboutDialog::eventFilter(QObject* watched, QEvent* event) {
    // Soltar, e não apertar: no clique rápido o segundo "apertar" chega como duplo clique.
    if (watched == ui->lblDoodle && event->type() == QEvent::MouseButtonRelease &&
        static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
        OnSumiClicked();
    }
    return QDialog::eventFilter(watched, event);
}

// Do quinto clique em diante, um nome por clique, em roda.
void AboutDialog::OnSumiClicked() {
    ++sumi_clicks_;
    if (sumi_clicks_ < kClicksToReveal) {
        return;
    }
    const RejectedName& name = kRejectedNames[static_cast<size_t>(sumi_clicks_ - kClicksToReveal) % kRejectedNames.size()];
    ui->lblSubtitle->setText(UiText::tr("O DRAW quase se chamou %1: %2")
                                 .arg(QString::fromLatin1(name.acronym), QString::fromLatin1(name.meaning)));
}

void AboutDialog::SetupCreditsUi() {
    setWindowTitle(UiText::tr("Créditos"));
    setFixedSize(440, 350);

    const auto& m = Theme::Active().metrics.modal;
    ui->mainLayout->setContentsMargins(m.about_margin_h_px, m.about_margin_top_px,
                                       m.about_margin_h_px, m.about_margin_bottom_px);
    ui->mainLayout->setSpacing(m.about_spacing_px);
    ui->creditsLayout->setStretch(1, 1);

    ui->lblCreditsTitle->setStyleSheet(ThemeProject::AboutModalTheme::TitleLabelStyle());
    ui->lblCredits->setStyleSheet(ThemeProject::AboutModalTheme::CreditsLabelStyle());
    ui->lblCredits->setText(UiText::tr("<b>Desenvolvimento & Engenharia:</b><br>"
        "Projeto DRAW Tiny Software? Talvez, mas definitivamente: SrShadowy.<br><br>"
        "<b>Design da Mascote Sumi (墨):</b><br>"
        "SrShadowy.<br><br>"
        "<b>Inspiração & Filosofia de UX:</b><br>"
        "PaintTool SAI & SAI 2 Epic Goat da epoca.<br><br>"
        "<b>Tecnologias Utilizadas:</b><br>"
        "C++20 Puro, Qt %1, CMake e Ninja Build System."
        "<br>Software livre sob a licença GPL-3.0.")
                                .arg(qVersion()));
    ui->pages->setCurrentWidget(ui->creditsPage);
}

void AboutDialog::ShowProgramAbout(QWidget* parent) {
    AboutDialog dlg(DialogType::Program, parent);
    dlg.exec();
}

void AboutDialog::ShowSumiAbout(QWidget* parent) {
    AboutDialog dlg(DialogType::Sumi, parent);
    dlg.exec();
}

void AboutDialog::ShowCredits(QWidget* parent) {
    AboutDialog dlg(DialogType::Credits, parent);
    dlg.exec();
}

} // namespace Draw
