// F11/F10 — persistencia do layout: captura/restaura snapshot e conecta os sinais que agendam
// a gravacao. Separado de window_layout_builder.cpp para nao estourar o teto G5.
#include "window_layout_builder.hpp"
#include "../canvas/floating_canvas_host.hpp"
#include "../main_window/startmain.h"
#include <QGuiApplication>
#include <QScreen>
#include <QTabWidget>
#include <QDockWidget>
#include <QMenuBar>
#include <QScrollArea>
#include <QStatusBar>
#include <algorithm>
#include <climits>

namespace Draw {

namespace {

[[nodiscard]] uint32_t PackColorRgba(Color32 c) noexcept {
    return (static_cast<uint32_t>(c.a) << 24) |
           (static_cast<uint32_t>(c.r) << 16) |
           (static_cast<uint32_t>(c.g) << 8) |
           static_cast<uint32_t>(c.b);
}

[[nodiscard]] Color32 UnpackColorRgba(uint32_t rgba) noexcept {
    return Color32(
        static_cast<uint8_t>((rgba >> 16) & 0xFFu),
        static_cast<uint8_t>((rgba >> 8) & 0xFFu),
        static_cast<uint8_t>(rgba & 0xFFu),
        static_cast<uint8_t>((rgba >> 24) & 0xFFu));
}

// Só o que é dos painéis encaixados; janela, cor, pincel e canvas solto ficam como estão em `to`.
void CopyDockLayout(const LayoutSnapshot& from, LayoutSnapshot& to) {
    to.color_tab_index = from.color_tab_index;
    to.dock_layer_width = from.dock_layer_width;
    to.dock_tool_width = from.dock_tool_width;
    to.dock_color_width = from.dock_color_width;
    to.dock_scratchpad_width = from.dock_scratchpad_width;
    to.qt_window_state = from.qt_window_state;
}

} // namespace

LayoutSnapshot WindowLayoutBuilder::FactorySnapshot() {
    // F9b: o Default e montado de constantes, nunca lido de arquivo. Geometria de fabrica; o
    // estado do Qt (docks/abas) nao e fixado aqui — "Restaurar Default" reaplica visibilidade e
    // deixa o Qt reconstruir o resto a partir dos defaults do proprio QMainWindow.
    LayoutSnapshot s;
    s.win_x = 0;
    s.win_y = 0;
    s.win_w = kDefaultWindowWidth;
    s.win_h = kDefaultWindowHeight;
    s.maximized = 0;
    s.color_tab_index = 0;
    s.active_tool_id = 0;
    s.active_category = 4;   // ToolCategory::Pen (default do LayoutSnapshot)
    s.stabilizer_level = static_cast<uint8_t>(kDefaultStabilizerLevel);
    s.dock_layer_width = 0;
    s.dock_tool_width = 0;
    s.dock_color_width = 0;
    s.dock_scratchpad_width = 0;
    s.primary_color_rgba = 0xFFE62828u;
    s.secondary_color_rgba = 0xFFFFFFFFu;
    s.canvas_floating = 0;
    return s;
}

uint16_t WindowLayoutBuilder::CaptureVisibility(const StartMain& window) {
    if (window.kept_dock_layout_) {
        return window.kept_dock_layout_->visible_components;
    }
    using CV = ComponentVisibility;
    uint16_t mask = 0;
    // No modo imersivo vale a visibilidade de antes do TAB (ver StartMain::IsShownOutsideImmersive).
    const auto mark = [&mask, &window](CV flag, const QWidget* widget) {
        if (window.IsShownOutsideImmersive(widget)) {
            mask = static_cast<uint16_t>(mask | ToMask(flag));
        }
    };
    mark(CV::Menu, window.menuBar());
    mark(CV::StatusBar, window.statusBar());
    mark(CV::TabBar, window.doc_tabs_);
    mark(CV::QuickBar, window.findChild<QScrollArea*>("QuickBarScrollArea"));
    mark(CV::DockTool, window.dock_tool_);
    mark(CV::DockScratchpad, window.dock_scratchpad_);
    mark(CV::DockColor, window.dock_color_);
    mark(CV::DockLayer, window.dock_layer_);
    return mask;
}

void WindowLayoutBuilder::ApplyVisibility(StartMain& window, uint16_t visible_components) {
    if (window.kept_dock_layout_) {
        window.kept_dock_layout_->visible_components = visible_components;
        return;
    }
    const bool guard = window.is_restoring_layout_;
    window.is_restoring_layout_ = true;

    const auto set = [visible_components](ComponentVisibility flag, QWidget* widget) {
        if (widget) {
            widget->setVisible((visible_components & ToMask(flag)) != 0);
        }
    };
    set(ComponentVisibility::Menu, window.menuBar());
    set(ComponentVisibility::StatusBar, window.statusBar());
    set(ComponentVisibility::TabBar, window.doc_tabs_);
    set(ComponentVisibility::QuickBar, window.findChild<QScrollArea*>("QuickBarScrollArea"));
    set(ComponentVisibility::DockTool, window.dock_tool_);
    set(ComponentVisibility::DockScratchpad, window.dock_scratchpad_);
    set(ComponentVisibility::DockColor, window.dock_color_);
    set(ComponentVisibility::DockLayer, window.dock_layer_);

    window.is_restoring_layout_ = guard;
}

void WindowLayoutBuilder::ConnectLayoutPersistence(StartMain& window) {
    window.layout_store_.SetSnapshotProvider([&window]() {
        return CaptureSnapshot(window);
    });

    auto schedule_save = [&window]() {
        if (!window.is_restoring_layout_) {
            window.layout_store_.ScheduleSave();
        }
    };
    auto hook_dock = [&](QDockWidget* dock) {
        if (!dock) {
            return;
        }
        dock->installEventFilter(&window);
        QObject::connect(dock, &QDockWidget::dockLocationChanged, &window, schedule_save);
        QObject::connect(dock, &QDockWidget::topLevelChanged, &window, schedule_save);
        QObject::connect(dock, &QDockWidget::visibilityChanged, &window, schedule_save);
    };

    for (QDockWidget* dock : window.AllDocks()) {
        hook_dock(dock);
    }

    if (window.color_tabs_) {
        QObject::connect(window.color_tabs_, &QTabWidget::currentChanged, &window, [&window](int) {
            if (!window.is_restoring_layout_) {
                window.layout_store_.SaveLayoutNow(CaptureSnapshot(window));
            }
        });
    }

    if (window.tool_panel_widget_) {
        QObject::connect(window.tool_panel_widget_, &ToolPanelWidget::toolChanged, &window, [&window](ToolId) {
            if (!window.is_restoring_layout_) {
                window.layout_store_.SaveLayoutNow(CaptureSnapshot(window));
            }
        });
    }
}

void WindowLayoutBuilder::DisconnectLayoutPersistence(StartMain& window) {
    window.is_restoring_layout_ = true;
    window.layout_store_.SetSnapshotProvider({});
    // F9c: o hook grava no WorkspaceProfileStore, que e membro declarado DEPOIS de layout_store_
    // (startmain.h) e portanto ja destruido quando ~WorkspaceLayoutStore chama FlushAll().
    // Limpa aqui, no corpo do destrutor de StartMain, antes que qualquer membro morra.
    window.layout_store_.SetPersistHook({});

    auto unhook_dock = [&window](QDockWidget* dock) {
        if (!dock) {
            return;
        }
        dock->removeEventFilter(&window);
        QObject::disconnect(dock, nullptr, &window, nullptr);
    };

    for (QDockWidget* dock : window.AllDocks()) {
        unhook_dock(dock);
    }

    if (window.color_tabs_) {
        QObject::disconnect(window.color_tabs_, nullptr, &window, nullptr);
    }
    if (window.tool_panel_widget_) {
        QObject::disconnect(window.tool_panel_widget_, nullptr, &window, nullptr);
    }
}

LayoutSnapshot WindowLayoutBuilder::CaptureSnapshot(const StartMain& window) {
    LayoutSnapshot s;
    const QRect geom = window.isMaximized() ? window.normalGeometry() : window.geometry();
    s.win_x = geom.x();
    s.win_y = geom.y();
    s.win_w = geom.width();
    s.win_h = geom.height();
    s.maximized = window.isMaximized() ? 1 : 0;

    s.dock_tool_width = window.dock_tool_ ? window.dock_tool_->width() : 0;
    s.dock_layer_width = window.dock_layer_ ? window.dock_layer_->width() : 0;
    s.dock_color_width = window.dock_color_ ? window.dock_color_->width() : 0;
    s.dock_scratchpad_width = window.dock_scratchpad_ ? window.dock_scratchpad_->width() : 0;
    s.color_tab_index = window.color_tabs_
                            ? static_cast<uint8_t>(std::max(0, window.color_tabs_->currentIndex()))
                            : 0;

    if (window.tool_panel_widget_) {
        s.active_tool_id = static_cast<uint8_t>(window.tool_panel_widget_->CurrentToolId());
        s.active_category = static_cast<uint8_t>(window.tool_panel_widget_->ActiveCategory());
        s.active_preset_id = window.tool_panel_widget_->ActivePresetId();
        s.stabilizer_level = static_cast<uint8_t>(std::clamp(
            static_cast<int>(window.tool_panel_widget_->CurrentParams().stabilizer), 0, 22));
    }

    if (window.color_wheel_widget_) {
        s.primary_color_rgba = PackColorRgba(window.color_wheel_widget_->LayerPrimaryColor());
        s.secondary_color_rgba = PackColorRgba(window.color_wheel_widget_->LayerSecondaryColor());
        s.transparent_active = window.color_wheel_widget_->IsTransparentActive() ? 1 : 0;
    }

    const QByteArray geo = window.saveGeometry();
    s.qt_geometry.assign(
        reinterpret_cast<const uint8_t*>(geo.constData()),
        reinterpret_cast<const uint8_t*>(geo.constData()) + geo.size());

    // F11: geometria do canvas flutuante (restaurada sem reencaixar por engano).
    s.canvas_floating = window.IsCanvasFloating() ? 1 : 0;
    const FloatingCanvasHost* active_host = window.GetFloatingCanvasHost();
    const QRect fg = active_host ? active_host->geometry() : window.last_floating_geometry_;
    if (fg.isValid()) {
        s.floating_x = fg.x();
        s.floating_y = fg.y();
        s.floating_w = fg.width();
        s.floating_h = fg.height();
    }

    const QByteArray st = window.DockStateOutsideImmersive();
    s.qt_window_state.assign(
        reinterpret_cast<const uint8_t*>(st.constData()),
        reinterpret_cast<const uint8_t*>(st.constData()) + st.size());

    if (window.kept_dock_layout_) {
        CopyDockLayout(window.kept_dock_layout_->layout, s);
    }
    return s;
}

void WindowLayoutBuilder::ApplySnapshot(StartMain& window, const LayoutSnapshot& snapshot) {
    LayoutSnapshot s = snapshot;
    if (window.kept_dock_layout_) {
        // Troca de perfil com a interface por zonas: os painéis do perfil novo ficam guardados, e na
        // janela só entram o lugar dela, a cor e o pincel.
        CopyDockLayout(s, window.kept_dock_layout_->layout);
        CopyDockLayout(LayoutSnapshot{}, s);
        s.color_tab_index = static_cast<uint8_t>(std::max(0, window.color_tabs_->currentIndex()));
    }
    const bool previous_guard = window.is_restoring_layout_;
    window.is_restoring_layout_ = true;
    if (!s.qt_window_state.empty()) {
        window.pending_factory_dock_heights_ = false;   // o arranjo do usuário manda
    }

    if (!s.qt_geometry.empty()) {
        window.restoreGeometry(QByteArray(
            reinterpret_cast<const char*>(s.qt_geometry.data()),
            static_cast<int>(s.qt_geometry.size())));
    } else if (s.win_w > 100 && s.win_h > 100) {
        window.setGeometry(s.win_x, s.win_y, s.win_w, s.win_h);
        if (s.maximized != 0) {
            window.setWindowState(window.windowState() | Qt::WindowMaximized);
        }
    }

    if (auto* screen = window.screen()) {
        const QRect avail = screen->availableGeometry();
        if (avail.isValid() && (window.width() > avail.width() || window.height() > avail.height() ||
            window.x() < avail.x() || window.y() < avail.y() ||
            window.x() + window.width() > avail.right() + 50 ||
            window.y() + window.height() > avail.bottom() + 50)) {
            const int w = std::min(window.width(), avail.width());
            const int h = std::min(window.height(), avail.height());
            const int x = std::clamp(window.x(), avail.x(), std::max(avail.x(), avail.right() - w));
            const int y = std::clamp(window.y(), avail.y(), std::max(avail.y(), avail.bottom() - h));
            window.setGeometry(x, y, w, h);
        }
    }

    if (!s.qt_window_state.empty()) {
        // O painel da sala acompanha a sala, não o layout: gravado aberto (o DRAW fechou no meio de
        // uma), não volta vazio; numa troca de perfil durante a sala, continua à vista.
        const bool room_panel_open = !window.dock_room_->isHidden();
        window.restoreState(QByteArray(
            reinterpret_cast<const char*>(s.qt_window_state.data()),
            static_cast<int>(s.qt_window_state.size())));
        window.dock_room_->setVisible(room_panel_open);
    }

    // Larguras dos docks: quando ha estado do Qt (v2), restoreState() acima ja devolve a geometria
    // exata dos docks. Reaplicar larguras capturadas noutro momento SOBREPORIA esse estado e faria
    // o saveState() seguinte divergir do gravado. Elas so valem quando nao ha estado Qt (v1/legado,
    // que guarda apenas a geometria da janela e as larguras no cabecalho).
    QList<QDockWidget*> resize_targets;
    QList<int> resize_widths;
    const int max_dock_width = std::max(180, window.width() / 3);
    const bool apply_dock_widths = s.qt_window_state.empty();
    if (apply_dock_widths && window.dock_tool_ && s.dock_tool_width > 50 &&
        !window.dock_tool_->isFloating()) {
        resize_targets << window.dock_tool_;
        resize_widths << std::min(s.dock_tool_width, max_dock_width);
    }
    if (apply_dock_widths && window.dock_layer_ && s.dock_layer_width > 50 &&
        !window.dock_layer_->isFloating()) {
        resize_targets << window.dock_layer_;
        resize_widths << std::min(s.dock_layer_width, max_dock_width);
    }
    if (!resize_targets.isEmpty()) {
        window.resizeDocks(resize_targets, resize_widths, Qt::Horizontal);
    }

    if (window.color_tabs_ && s.color_tab_index < window.color_tabs_->count()) {
        window.color_tabs_->setCurrentIndex(s.color_tab_index);
    }

    const Color32 primary = UnpackColorRgba(s.primary_color_rgba);
    const Color32 secondary = UnpackColorRgba(s.secondary_color_rgba);
    const bool transparent = (s.transparent_active != 0);
    if (window.color_wheel_widget_) {
        window.color_wheel_widget_->SetPaletteColors(primary, secondary, transparent);
        const Color32 effective = transparent ? Color32::Transparent() : primary;
        window.color_sliders_widget_->SetColor(effective);
        window.brush_engine_.SetActiveColor(effective);
        window.scratchpad_widget_->SetActiveColor(effective);
        window.canvas_widget_->SetSecondaryColor(secondary);
        window.tool_panel_widget_->SetColors(effective, secondary, transparent);
    }

    window.OnStabilizerChanged(static_cast<int>(s.stabilizer_level));
    if (window.tool_panel_widget_) {
        window.tool_panel_widget_->RestoreSelection(static_cast<ToolId>(s.active_tool_id), s.active_preset_id);
        window.brush_engine_.SetParams(window.tool_panel_widget_->CurrentParams());
    }

    // F11: o canvas flutuante e restaurado por ultimo, depois de a janela principal estar
    // posicionada (a geometria flutuante e absoluta na tela).
    const bool has_floating_geometry = s.floating_w > 100 && s.floating_h > 100;
    if (has_floating_geometry) {
        window.last_floating_geometry_ = QRect(s.floating_x, s.floating_y, s.floating_w, s.floating_h);
    }
    if (s.canvas_floating != 0) {
        if (window.FloatCanvas() && window.GetFloatingCanvasHost() && has_floating_geometry) {
            window.GetFloatingCanvasHost()->setGeometry(window.last_floating_geometry_);
        }
    } else {
        window.DockCanvas();
    }

    window.is_restoring_layout_ = previous_guard;
}

} // namespace Draw
