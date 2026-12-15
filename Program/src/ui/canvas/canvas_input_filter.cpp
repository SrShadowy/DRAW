#include "canvas_input_filter.hpp"
#include "../../core/base/logger.hpp"
#include <QMouseEvent>
#include <QPointingDevice>
#include <QTabletEvent>
#include <QTouchEvent>
#include <cstdlib>
#include <string_view>

namespace Draw {

namespace {

constexpr const char* kInputLogEnv = "DRAW_INPUT_LOG";
constexpr const char* kInputLogTag = "Entrada";

PointerOrigin OriginOfDevice(const QPointingDevice* device) noexcept {
    if (!device) {
        return PointerOrigin::Mouse;
    }
    switch (device->type()) {
        case QInputDevice::DeviceType::TouchScreen:
            return PointerOrigin::Touch;
        case QInputDevice::DeviceType::Stylus:
        case QInputDevice::DeviceType::Airbrush:
        case QInputDevice::DeviceType::Puck:
            return PointerOrigin::Pen;
        default:
            break;
    }
    const QPointingDevice::PointerType pointer = device->pointerType();
    if (pointer == QPointingDevice::PointerType::Pen || pointer == QPointingDevice::PointerType::Eraser) {
        return PointerOrigin::Pen;
    }
    return PointerOrigin::Mouse;
}

const char* OriginName(PointerOrigin origin) noexcept {
    switch (origin) {
        case PointerOrigin::Mouse: return "mouse";
        case PointerOrigin::Pen: return "caneta";
        case PointerOrigin::Touch: return "toque";
    }
    return "?";
}

const char* EventName(QEvent::Type type) noexcept {
    switch (type) {
        case QEvent::TabletPress: return "TabletPress";
        case QEvent::TabletMove: return "TabletMove";
        case QEvent::TabletRelease: return "TabletRelease";
        case QEvent::TabletEnterProximity: return "TabletEnterProximity";
        case QEvent::TabletLeaveProximity: return "TabletLeaveProximity";
        case QEvent::MouseButtonPress: return "MousePress";
        case QEvent::MouseMove: return "MouseMove";
        case QEvent::MouseButtonRelease: return "MouseRelease";
        case QEvent::MouseButtonDblClick: return "MouseDoubleClick";
        case QEvent::TouchBegin: return "TouchBegin";
        case QEvent::TouchUpdate: return "TouchUpdate";
        case QEvent::TouchEnd: return "TouchEnd";
        case QEvent::TouchCancel: return "TouchCancel";
        case QEvent::ContextMenu: return "ContextMenu";
        default: return nullptr;
    }
}

bool IsMoveEvent(QEvent::Type type) noexcept {
    return type == QEvent::TabletMove || type == QEvent::MouseMove || type == QEvent::TouchUpdate;
}

} // namespace

PointerOrigin OriginOf(const QMouseEvent& event) noexcept {
    return OriginOfDevice(event.pointingDevice());
}

bool ShouldIgnoreMouse(const QMouseEvent& event, bool tablet_seen) noexcept {
    const PointerOrigin origin = OriginOf(event);
    if (origin == PointerOrigin::Touch) {
        return true;
    }
    if (origin != PointerOrigin::Pen || !tablet_seen) {
        return false;
    }
    // Caneta pairando (movimento sem botão) não é cópia de traço: é por ele que o Windows Ink
    // informa onde a caneta está. Descartá-lo deixava a bolinha do pincel parada.
    const bool hover = event.type() == QEvent::MouseMove && event.buttons() == Qt::NoButton;
    return !hover;
}

bool IsTouchEvent(QEvent::Type type) noexcept {
    return type == QEvent::TouchBegin || type == QEvent::TouchUpdate ||
           type == QEvent::TouchEnd || type == QEvent::TouchCancel;
}

bool InputDiagnostics::Enabled() noexcept {
    static const bool enabled = [] {
        const char* value = std::getenv(kInputLogEnv);
        return value && std::string_view(value) != "0" && *value != '\0';
    }();
    return enabled;
}

void InputDiagnostics::Log(const QEvent* event) {
    if (!event || !Enabled()) {
        return;
    }
    const QEvent::Type type = event->type();
    const char* name = EventName(type);
    if (!name) {
        return;
    }
    const auto* pointer_event = dynamic_cast<const QPointerEvent*>(event);
    const QPointingDevice* device = pointer_event ? pointer_event->pointingDevice() : nullptr;
    const PointerOrigin origin = OriginOfDevice(device);

    // Movimento repetido da mesma origem não acrescenta nada ao diagnóstico.
    static QEvent::Type last_type = QEvent::None;
    static PointerOrigin last_origin = PointerOrigin::Mouse;
    const bool repeated_move = IsMoveEvent(type) && type == last_type && origin == last_origin;
    last_type = type;
    last_origin = origin;
    if (repeated_move) {
        return;
    }

    const std::string device_name = device ? device->name().toStdString() : std::string("(sem dispositivo)");
    const int device_type = device ? static_cast<int>(device->type()) : -1;
    const int pointer_type = device ? static_cast<int>(device->pointerType()) : -1;
    if (const auto* tablet = dynamic_cast<const QTabletEvent*>(event)) {
        LOG_INFO(kInputLogTag, "{} origem={} dispositivo='{}' tipo={} ponteiro={} botoes={} pressao={:.3f}",
                 name, OriginName(origin), device_name, device_type, pointer_type,
                 static_cast<int>(tablet->buttons()), tablet->pressure());
        return;
    }
    if (const auto* mouse = dynamic_cast<const QMouseEvent*>(event)) {
        LOG_INFO(kInputLogTag, "{} origem={} dispositivo='{}' tipo={} ponteiro={} botao={} botoes={}",
                 name, OriginName(origin), device_name, device_type, pointer_type,
                 static_cast<int>(mouse->button()), static_cast<int>(mouse->buttons()));
        return;
    }
    if (const auto* touch = dynamic_cast<const QTouchEvent*>(event)) {
        LOG_INFO(kInputLogTag, "{} origem={} dispositivo='{}' tipo={} pontos={}",
                 name, OriginName(origin), device_name, device_type, touch->pointCount());
        return;
    }
    LOG_INFO(kInputLogTag, "{} origem={} dispositivo='{}' tipo={}", name, OriginName(origin), device_name,
             device_type);
}

} // namespace Draw
