// Preferências → Placa de vídeo: a lista das placas da máquina e o seletor. A listagem do Linux é
// conferida contra uma pasta de mentira no formato de /sys/class/drm (duas placas, como num
// notebook com integrada e dedicada) e uma base de nomes de mentira; a página, contra as
// preferências que ela edita. A escolha de verdade (o sistema usar a placa pedida) depende da
// máquina e fica para a conferência à mão: rode com DRAW_TEST_GPU_DEVICE=<id> para ver qual placa
// o contexto pega.
#include "../src/ui/gpu/gpu_context.hpp"
#include "../src/ui/gpu/gpu_devices.hpp"
#include "../src/ui/preferences/gpu_preferences_page.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void WriteFile(const QString& path, const QByteArray& text) {
    QFile file(path);
    const bool opened = file.open(QIODevice::WriteOnly);
    assert(opened);
    (void)opened;
    file.write(text);
}

// Uma placa PCI como o núcleo a mostra: a pasta do dispositivo e o cardN que aponta para ela.
void AddCard(const QDir& root, const QString& card, const QString& address, const QByteArray& vendor,
             const QByteArray& device, const QByteArray& boot_vga) {
    const QString pci = root.filePath(QStringLiteral("pci/") + address);
    assert(QDir().mkpath(pci));
    WriteFile(pci + QStringLiteral("/vendor"), vendor + "\n");
    WriteFile(pci + QStringLiteral("/device"), device + "\n");
    WriteFile(pci + QStringLiteral("/boot_vga"), boot_vga + "\n");
    const QString card_dir = root.filePath(QStringLiteral("drm/") + card);
    assert(QDir().mkpath(card_dir));
    const bool linked = QFile::link(pci, card_dir + QStringLiteral("/device"));
    assert(linked);
    (void)linked;
}

#ifdef Q_OS_LINUX
// Teste 1: notebook com integrada (a da tela) e dedicada, mais as pastas que não são placas.
void TestListsBothCards() {
    QTemporaryDir temp;
    assert(temp.isValid());
    const QDir root(temp.path());
    AddCard(root, QStringLiteral("card0"), QStringLiteral("0000:00:02.0"), "0x8086", "0xa7a0", "1");
    AddCard(root, QStringLiteral("card1"), QStringLiteral("0000:01:00.0"), "0x10de", "0x28a0", "0");
    AddCard(root, QStringLiteral("card2"), QStringLiteral("0000:0e:00.0"), "0x1002", "0xffff", "0");
    assert(QDir().mkpath(root.filePath(QStringLiteral("drm/card0-eDP-1"))));   // saída, não placa
    assert(QDir().mkpath(root.filePath(QStringLiteral("drm/renderD128"))));
    assert(QDir().mkpath(root.filePath(QStringLiteral("drm/card9"))));         // sem dispositivo PCI
    const QString pci_ids = root.filePath(QStringLiteral("pci.ids"));
    WriteFile(pci_ids, "# base de teste\n"
                       "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n"
                       "\t7550  Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]\n"
                       "10de  NVIDIA Corporation\n"
                       "\t28a0  AD107M [GeForce RTX 4060 Max-Q / Mobile]\n"
                       "\t\t1043 1e43  subsistema que nao conta\n"
                       "8086  Intel Corporation\n"
                       "\ta7a0  Raptor Lake-P [Iris Xe Graphics]\n");

    const std::vector<Gpu::Device> devices = Gpu::ListDevicesFromSysfs(root.filePath(QStringLiteral("drm")), pci_ids);
    assert(devices.size() == 3);
    assert(devices[0].id == QStringLiteral("pci-0000_00_02_0"));
    assert(devices[0].name == QStringLiteral("Intel Iris Xe Graphics"));
    assert(devices[0].primary);
    assert(devices[1].id == QStringLiteral("pci-0000_01_00_0"));
    assert(devices[1].name == QStringLiteral("NVIDIA GeForce RTX 4060 Max-Q / Mobile"));
    assert(!devices[1].primary);
    // Modelo que a base não conhece: o fabricante e os números, em vez de sumir da lista.
    assert(devices[2].name == QStringLiteral("AMD (1002:ffff)"));

    // Sem a base de nomes a lista continua inteira.
    const std::vector<Gpu::Device> unnamed =
        Gpu::ListDevicesFromSysfs(root.filePath(QStringLiteral("drm")), root.filePath(QStringLiteral("nao-existe")));
    assert(unnamed.size() == 3 && unnamed[1].name == QStringLiteral("NVIDIA (10de:28a0)"));
    assert(Gpu::ListDevicesFromSysfs(root.filePath(QStringLiteral("nada")), pci_ids).empty());
    std::cout << "Teste 1: integrada, dedicada e modelo desconhecido listados com nome e identificador. OK\n";
}
#endif

// Teste 2: a página edita uma cópia das preferências e não perde uma escolha que saiu da máquina.
void TestPageRoundTrip() {
    DisplaySettings display;
    display.gpu_stamp = true;
    GpuDeviceSettings device;
    device.device_id = "pci-9999_99_99_9";   // placa que não existe nesta máquina
    GpuPreferencesPage page(display, device);

    assert(!page.ViewCheck()->isChecked() && page.StampCheck()->isChecked());
    assert(page.DeviceCombo()->itemData(0).toString().isEmpty());   // a primeira é sempre "automática"
    assert(page.DeviceCombo()->currentData().toString() == QStringLiteral("pci-9999_99_99_9"));
    assert(page.DeviceCombo()->currentText().contains(QStringLiteral("não encontrada")));
    assert(page.EditedDevice() == device);
    assert(page.EditedDisplay() == display);
    // Toda placa da máquina está na lista, depois de "automática".
    const std::vector<Gpu::Device> devices = Gpu::ListDevices();
    assert(page.DeviceCombo()->count() == static_cast<int>(devices.size()) + 2);
    for (const Gpu::Device& listed : devices) {
        assert(page.DeviceCombo()->findData(listed.id) > 0);
    }

    page.DeviceCombo()->setCurrentIndex(0);
    page.ViewCheck()->setChecked(true);
    page.StampCheck()->setChecked(false);
    assert(page.EditedDevice().device_id.empty());
    assert(page.EditedDisplay().gpu_view && !page.EditedDisplay().gpu_stamp);

    page.SetSettings(DisplaySettings{}, GpuDeviceSettings{});   // "restaurar padrões"
    assert(!page.ViewCheck()->isChecked() && !page.StampCheck()->isChecked());
    assert(page.DeviceCombo()->currentIndex() == 0);
    assert(page.DeviceCombo()->count() == static_cast<int>(devices.size()) + 1);   // a que sumiu sai da lista
    assert(!page.DeviceNote()->text().isEmpty() && !page.StatusLabel()->text().isEmpty());
    std::cout << "Teste 2: a pagina edita placa e opcoes, e guarda a escolha de uma placa que saiu. OK\n";
}

// Conferência à mão: DRAW_TEST_GPU_DEVICE=<id> mostra qual placa o contexto pega com essa escolha.
void ShowRendererForRequestedDevice() {
    const QString requested = qEnvironmentVariable("DRAW_TEST_GPU_DEVICE");
    if (requested.isEmpty()) {
        return;
    }
    const bool applied = Gpu::ApplyDevicePreference(requested);
    Gpu::Context* context = Gpu::Context::Shared();
    const bool current = context && context->MakeCurrent();
    std::cout << "  pedido: " << requested.toStdString() << (applied ? "" : " (nao pode valer nesta sessao)")
              << " -> contexto em: " << (current ? context->RendererName().toStdString() : "sem OpenGL") << "\n";
    if (current) {
        context->DoneCurrent();
    }
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
#ifdef Q_OS_LINUX
    TestListsBothCards();
#else
    std::cout << "Teste 1: pulado (a listagem por /sys so existe no Linux)\n";
#endif
    for (const Gpu::Device& device : Gpu::ListDevices()) {
        std::cout << "  placa desta maquina: " << device.name.toStdString() << " [" << device.id.toStdString() << "]"
                  << (device.primary ? " (a da tela)" : "") << "\n";
    }
    ShowRendererForRequestedDevice();
    TestPageRoundTrip();
    std::cout << "GpuDevices: OK\n";
    return 0;
}
