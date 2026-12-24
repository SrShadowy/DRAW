#include "gpu_devices.hpp"
#include "gpu_context.hpp"
#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QTextStream>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace Draw::Gpu {

namespace {

QString g_applied_id;

#ifdef Q_OS_WIN

// Perfis que o Windows oferece por aplicativo (valores de GpuPreference em UserGpuPreferences).
constexpr const char* kHighPerformanceId = "windows-high-performance";
constexpr const char* kPowerSavingId = "windows-power-saving";
constexpr int kWindowsPowerSaving = 1;
constexpr int kWindowsHighPerformance = 2;
constexpr const char* kGpuPreferencesKey = "HKEY_CURRENT_USER\\Software\\Microsoft\\DirectX\\UserGpuPreferences";

// Nomes dos adaptadores de vídeo que o sistema conhece, sem repetir (um adaptador aparece uma vez
// por saída).
QStringList AdapterNames() {
    QStringList names;
    DISPLAY_DEVICEW device{};
    device.cb = sizeof(device);
    for (DWORD index = 0; EnumDisplayDevicesW(nullptr, index, &device, 0); ++index) {
        const QString name = QString::fromWCharArray(device.DeviceString).trimmed();
        if (!name.isEmpty() && !names.contains(name)) {
            names.push_back(name);
        }
    }
    return names;
}

#else

constexpr const char* kNvidiaDriver = "nvidia";
constexpr int kPciIdHexDigits = 4;
constexpr int kPciIdBase = 16;

struct Vendor {
    int id;
    const char* name;
};
constexpr Vendor kVendors[] = {{0x1002, "AMD"}, {0x10de, "NVIDIA"}, {0x8086, "Intel"}};

QString ReadLine(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readLine()).trimmed() : QString();
}

// "0x1002" -> 0x1002; -1 se o arquivo não existir ou não for um número.
int ReadHex(const QString& path) {
    bool ok = false;
    const int value = ReadLine(path).toInt(&ok, kPciIdBase);
    return ok ? value : -1;
}

QString VendorName(int vendor) {
    for (const Vendor& known : kVendors) {
        if (known.id == vendor) {
            return QString::fromLatin1(known.name);
        }
    }
    return UiText::tr("Placa");
}

// Nome do modelo na base pci.ids ("Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]"), ou "" se não achar.
// Formato: a linha do fabricante começa na coluna 0 com 4 dígitos hex; as dos modelos dele vêm
// depois, com um tab na frente.
QString ModelName(const QString& pci_ids_path, int vendor, int device) {
    QFile file(pci_ids_path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    const QString vendor_prefix = QStringLiteral("%1 ").arg(vendor, kPciIdHexDigits, kPciIdBase, QLatin1Char('0'));
    const QString device_prefix = QStringLiteral("\t%1 ").arg(device, kPciIdHexDigits, kPciIdBase, QLatin1Char('0'));
    QTextStream lines(&file);
    bool in_vendor = false;
    while (!lines.atEnd()) {
        const QString line = lines.readLine();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (!line.startsWith(QLatin1Char('\t'))) {
            if (in_vendor) {
                return QString();   // acabaram os modelos do fabricante
            }
            in_vendor = line.startsWith(vendor_prefix);
            continue;
        }
        if (in_vendor && line.startsWith(device_prefix)) {
            return line.mid(device_prefix.size()).trimmed();
        }
    }
    return QString();
}

// "Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]" -> "AMD Radeon RX 9070/9070 XT/9070 GRE": o nome de
// venda vem entre colchetes; o de fora é o codinome do chip.
QString FriendlyName(int vendor, int device, const QString& model) {
    const QString maker = VendorName(vendor);
    if (model.isEmpty()) {
        return QStringLiteral("%1 (%2:%3)")
            .arg(maker)
            .arg(vendor, kPciIdHexDigits, kPciIdBase, QLatin1Char('0'))
            .arg(device, kPciIdHexDigits, kPciIdBase, QLatin1Char('0'));
    }
    static const QRegularExpression in_brackets(QStringLiteral("\\[([^\\]]+)\\]\\s*$"));
    const QRegularExpressionMatch sold_as = in_brackets.match(model);
    return QStringLiteral("%1 %2").arg(maker, sold_as.hasMatch() ? sold_as.captured(1) : model);
}

// Identificador da placa cuja pasta em /sys/class/drm é `device_dir`. O endereço PCI
// ("0000:03:00.0") é o nome da pasta para onde `device` aponta; o Mesa aceita em DRI_PRIME o mesmo
// endereço com "pci-" na frente e '_' no lugar de ':' e '.'.
QString DeviceIdOf(const QString& device_dir) {
    QString address = QFileInfo(device_dir).canonicalFilePath().section(QLatin1Char('/'), -1);
    return QStringLiteral("pci-") + address.replace(QLatin1Char(':'), QLatin1Char('_'))
                                           .replace(QLatin1Char('.'), QLatin1Char('_'));
}

// Driver do núcleo que cuida da placa em `id` ("amdgpu", "i915", "nvidia"...), ou "".
QString DriverOf(const QString& drm_root, const QString& id) {
    const QDir drm(drm_root);
    static const QRegularExpression card_name(QStringLiteral("^card\\d+$"));
    for (const QString& entry : drm.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString device_dir = drm.filePath(entry) + QStringLiteral("/device");
        if (!card_name.match(entry).hasMatch()) {
            continue;
        }
        if (DeviceIdOf(device_dir) == id) {
            return QFileInfo(device_dir + QStringLiteral("/driver")).canonicalFilePath().section(QLatin1Char('/'), -1);
        }
    }
    return QString();
}

#endif // Q_OS_WIN

} // namespace

std::vector<Device> ListDevicesFromSysfs(const QString& drm_root, const QString& pci_ids_path) {
    std::vector<Device> devices;
#ifndef Q_OS_WIN
    const QDir drm(drm_root);
    static const QRegularExpression card_name(QStringLiteral("^card\\d+$"));
    for (const QString& entry : drm.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (!card_name.match(entry).hasMatch()) {
            continue;
        }
        const QString device_dir = drm.filePath(entry) + QStringLiteral("/device");
        const int vendor = ReadHex(device_dir + QStringLiteral("/vendor"));
        const int model = ReadHex(device_dir + QStringLiteral("/device"));
        if (vendor < 0 || model < 0) {
            continue;   // não é uma placa PCI (saída virtual, por exemplo)
        }
        Device device;
        device.id = DeviceIdOf(device_dir);
        device.name = FriendlyName(vendor, model, ModelName(pci_ids_path, vendor, model));
        device.primary = ReadLine(device_dir + QStringLiteral("/boot_vga")) == QStringLiteral("1");
        devices.push_back(device);
    }
#else
    Q_UNUSED(drm_root);
    Q_UNUSED(pci_ids_path);
#endif
    return devices;
}

std::vector<Device> ListDevices() {
#ifdef Q_OS_WIN
    // O Windows não deixa apontar uma placa pelo nome: mostra as que existem e oferece os dois
    // perfis que ele entende.
    const QString adapters = AdapterNames().join(QStringLiteral(", "));
    return {Device{QString::fromLatin1(kHighPerformanceId),
                   UiText::tr("Alto desempenho, a placa dedicada (%1)").arg(adapters), false},
            Device{QString::fromLatin1(kPowerSavingId),
                   UiText::tr("Economia de energia, a placa integrada (%1)").arg(adapters), true}};
#elif defined(Q_OS_LINUX)
    static const QString kPciIdPaths[] = {QStringLiteral("/usr/share/hwdata/pci.ids"),
                                          QStringLiteral("/usr/share/misc/pci.ids")};
    QString pci_ids;
    for (const QString& path : kPciIdPaths) {
        if (QFile::exists(path)) {
            pci_ids = path;
            break;
        }
    }
    return ListDevicesFromSysfs(QStringLiteral("/sys/class/drm"), pci_ids);
#else
    return {};
#endif
}

QString AppliedDevicePreference() { return g_applied_id; }

bool ApplyDevicePreference(const QString& id) {
#ifdef Q_OS_WIN
    // O Windows escolhe a placa do processo quando ele abre: a troca sempre vale no próximo início.
    // "Automática" não apaga uma escolha que a pessoa tenha feito nas Configurações do Windows.
    const bool high = id == QString::fromLatin1(kHighPerformanceId);
    if (high || id == QString::fromLatin1(kPowerSavingId)) {
        QSettings preferences(QString::fromLatin1(kGpuPreferencesKey), QSettings::NativeFormat);
        preferences.setValue(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()),
                             QStringLiteral("GpuPreference=%1;").arg(high ? kWindowsHighPerformance
                                                                          : kWindowsPowerSaving));
    }
    return false;
#else
#if QT_CONFIG(opengl)
    if (Context::WasCreated()) {
        return id == g_applied_id;   // a placa desta sessão já foi decidida
    }
#endif
    g_applied_id = id;
    if (id.isEmpty()) {
        return true;   // automática: o que o ambiente já diz (inclusive um DRI_PRIME posto à mão) vale
    }
    qputenv("DRI_PRIME", id.toUtf8());
    // Driver proprietário da NVIDIA: o offload é pedido por variáveis próprias, não por DRI_PRIME.
    if (DriverOf(QStringLiteral("/sys/class/drm"), id) == QString::fromLatin1(kNvidiaDriver)) {
        qputenv("__NV_PRIME_RENDER_OFFLOAD", "1");
        qputenv("__GLX_VENDOR_LIBRARY_NAME", kNvidiaDriver);
    }
    LOG_INFO("GPU", "Placa pedida para o DRAW: {}", id.toStdString());
    return true;
#endif
}

} // namespace Draw::Gpu
