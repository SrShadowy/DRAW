#include "gpu_preferences_page.hpp"
#include "../gpu/gpu_context.hpp"
#include "../gpu/gpu_devices.hpp"
#include "../gpu/gpu_status.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

namespace Draw {

namespace {

constexpr int kStatusRefreshMs = 500;
constexpr quint64 kBytesPerMegabyte = quint64{1} << 20;

QLabel* Note(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setEnabled(false);   // texto de apoio: mais apagado que a opção
    return label;
}

QString BackendName(Gpu::Backend backend) {
    return backend == Gpu::Backend::OpenGl ? QStringLiteral("placa de vídeo") : QStringLiteral("processador");
}

// O nome que o driver dá à placa em uso nesta sessão, ou "" se ela ainda não foi usada.
QString ActiveRenderer() {
#if QT_CONFIG(opengl)
    if (Gpu::Context::WasCreated()) {
        const Gpu::Context* context = Gpu::Context::Shared();
        return context ? context->RendererName() : QString();
    }
#endif
    return QString();
}

} // namespace

GpuPreferencesPage::GpuPreferencesPage(const DisplaySettings& display, const GpuDeviceSettings& device,
                                       QWidget* parent)
    : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);

    auto* device_box = new QGroupBox(QStringLiteral("Placa usada pelo DRAW"), this);
    auto* device_form = new QFormLayout(device_box);
    device_combo_ = new QComboBox(device_box);
    device_combo_->setObjectName(QStringLiteral("gpuDevice"));
    device_combo_->setToolTip(QStringLiteral(
        "Em notebook com placa integrada e dedicada, a escolha automática costuma cair na integrada. "
        "Escolha a dedicada aqui para o DRAW trabalhar nela."));
    device_form->addRow(QStringLiteral("Placa:"), device_combo_);
    device_note_ = Note(QString(), device_box);
    device_note_->setObjectName(QStringLiteral("gpuDeviceNote"));
    device_form->addRow(device_note_);
    layout->addWidget(device_box);

    auto* work_box = new QGroupBox(QStringLiteral("O que a placa faz (BETA)"), this);
    auto* work_layout = new QVBoxLayout(work_box);
    view_check_ = new QCheckBox(QStringLiteral("Desenhar a tela pela placa de vídeo"), work_box);
    view_check_->setObjectName(QStringLiteral("gpuViewBeta"));
    work_layout->addWidget(view_check_);
    work_layout->addWidget(Note(QStringLiteral(
        "A placa desenha a vista quando o zoom está abaixo de 100% ou a tela está girada. O desenho "
        "gravado não muda."), work_box));
    stamp_check_ = new QCheckBox(QStringLiteral("Usar a placa de vídeo nas ferramentas"), work_box);
    stamp_check_->setObjectName(QStringLiteral("gpuStampBeta"));
    work_layout->addWidget(stamp_check_);
    work_layout->addWidget(Note(QStringLiteral(
        "Toda ferramenta que já sabe trabalhar pela placa passa a usá-la; as outras continuam no "
        "processador, sem você precisar escolher. Hoje vão pela placa os pincéis de dedo, os que "
        "carregam tinta, o Desfoque e os pincéis comuns quando misturam por pigmento: bem mais "
        "rápido com pincel grande, com o resultado mudando muito pouco. Pincel comum sem pigmento "
        "fica no processador, que nesse caso já é o mais rápido. "
        "O bloco \"Agora\", abaixo, diz quem está fazendo cada coisa e por quê."), work_box));
    layout->addWidget(work_box);

    auto* status_box = new QGroupBox(QStringLiteral("Agora"), this);
    auto* status_layout = new QVBoxLayout(status_box);
    status_label_ = new QLabel(status_box);
    status_label_->setObjectName(QStringLiteral("gpuStatus"));
    status_label_->setWordWrap(true);
    status_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status_layout->addWidget(status_label_);
    layout->addWidget(status_box);
    layout->addStretch(1);

    refresh_timer_.setInterval(kStatusRefreshMs);
    connect(&refresh_timer_, &QTimer::timeout, this, &GpuPreferencesPage::RefreshStatus);
    connect(device_combo_, &QComboBox::currentIndexChanged, this, &GpuPreferencesPage::RefreshStatus);
    SetSettings(display, device);
}

void GpuPreferencesPage::FillDevices(const QString& selected_id) {
    const QSignalBlocker blocker(device_combo_);
    device_combo_->clear();
    device_combo_->addItem(QStringLiteral("Automática (a que o sistema escolher)"), QString());
    bool found = selected_id.isEmpty();
    for (const Gpu::Device& device : Gpu::ListDevices()) {
        const QString label = device.primary ? QStringLiteral("%1 — a da tela").arg(device.name) : device.name;
        device_combo_->addItem(label, device.id);
        found = found || device.id == selected_id;
    }
    // Escolha gravada de uma placa que não está mais na máquina: continua na lista, para a pessoa
    // ver o que estava escolhido em vez de a preferência mudar sozinha.
    if (!found) {
        device_combo_->addItem(QStringLiteral("Placa não encontrada (%1)").arg(selected_id), selected_id);
    }
    device_combo_->setCurrentIndex(std::max(0, device_combo_->findData(selected_id)));
}

void GpuPreferencesPage::SetSettings(const DisplaySettings& display, const GpuDeviceSettings& device) {
    FillDevices(QString::fromStdString(device.device_id));
    view_check_->setChecked(display.gpu_view);
    stamp_check_->setChecked(display.gpu_stamp);
    RefreshStatus();
}

DisplaySettings GpuPreferencesPage::EditedDisplay() const {
    DisplaySettings display;
    display.gpu_view = view_check_->isChecked();
    display.gpu_stamp = stamp_check_->isChecked();
    return display;
}

GpuDeviceSettings GpuPreferencesPage::EditedDevice() const {
    GpuDeviceSettings device;
    device.device_id = device_combo_->currentData().toString().toStdString();
    return device;
}

void GpuPreferencesPage::RefreshStatus() {
    const QString renderer = ActiveRenderer();
    const QString chosen = device_combo_->currentData().toString();
    QString note = renderer.isEmpty()
        ? QStringLiteral("A placa ainda não foi usada nesta sessão.")
        : QStringLiteral("Em uso nesta sessão: %1.").arg(renderer);
#ifdef Q_OS_WIN
    // No Windows a placa do programa é decidida quando ele abre.
    const bool needs_restart = !chosen.isEmpty();
#else
    const bool needs_restart = !renderer.isEmpty() && chosen != Gpu::AppliedDevicePreference();
#endif
    if (needs_restart) {
        note += QStringLiteral(" A troca de placa vale ao reiniciar o DRAW.");
    }
    device_note_->setText(note);

    const Gpu::Status status = Gpu::Settings::CurrentStatus();
    status_label_->setText(
        QStringLiteral("Tela: %1 (%2)\nPincelada: %3 (%4)\nEnviado à placa: %5 ladrilhos da tela e %6 da camada · "
                       "lido de volta: %7 MB · memória de vídeo em uso: %8 MB")
            .arg(BackendName(status.view), status.view_reason, BackendName(status.stamp), status.stamp_reason)
            .arg(status.view_tiles_uploaded)
            .arg(status.stamp_tiles_uploaded)
            .arg(status.readback_bytes / kBytesPerMegabyte)
            .arg((status.view_texture_bytes + status.stamp_texture_bytes) / kBytesPerMegabyte));
}

void GpuPreferencesPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    RefreshStatus();
    refresh_timer_.start();
}

void GpuPreferencesPage::hideEvent(QHideEvent* event) {
    refresh_timer_.stop();
    QWidget::hideEvent(event);
}

} // namespace Draw
