#include "floating_canvas_controller.hpp"
#include "floating_canvas_host.hpp"
#include "canvas_snapshot_view.hpp"
#include "canvas_widget.hpp"
#include "../main_window/startmain.h"
#include "../common/ui_text.hpp"
#include <QSignalBlocker>
#include <QTabBar>
#include <QVBoxLayout>
#include <algorithm>

namespace Draw {

namespace {

bool IsValidIndex(int index, size_t count) {
    return index >= 0 && index < static_cast<int>(count);
}

} // namespace

int FloatingCanvasController::IndexOfCanvas(const StartMain& window, const Canvas* canvas) {
    if (!canvas) {
        return -1;
    }
    for (size_t i = 0; i < window.docs_.size(); ++i) {
        if (window.docs_[i].canvas.get() == canvas) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int FloatingCanvasController::IndexOfHost(const StartMain& window, const FloatingCanvasHost* host) {
    if (!host) {
        return -1;
    }
    for (size_t i = 0; i < window.docs_.size(); ++i) {
        if (window.docs_[i].floating_host == host) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int FloatingCanvasController::VisibleTabCount(const StartMain& window) {
    if (!window.doc_tabs_) {
        return 0;
    }
    int visible = 0;
    for (int i = 0; i < window.doc_tabs_->count(); ++i) {
        if (window.doc_tabs_->isTabVisible(i)) {
            ++visible;
        }
    }
    return visible;
}

int FloatingCanvasController::NearestVisibleTab(const StartMain& window, int index) {
    if (!window.doc_tabs_) {
        return -1;
    }
    const int count = window.doc_tabs_->count();
    for (int distance = 0; distance < count; ++distance) {
        const int after = index + distance;
        if (after >= 0 && after < count && window.doc_tabs_->isTabVisible(after)) {
            return after;
        }
        const int before = index - distance;
        if (before >= 0 && before < count && window.doc_tabs_->isTabVisible(before)) {
            return before;
        }
    }
    return -1;
}

void FloatingCanvasController::SetTabHidden(StartMain& window, int index, bool hidden) {
    // Ocultar a aba ativa faz o QTabBar pular para a vizinha; o documento ativo nao muda aqui.
    const int current = window.doc_tabs_->currentIndex();
    const QSignalBlocker block(window.doc_tabs_);
    window.doc_tabs_->setTabVisible(index, !hidden);
    if (current >= 0 && window.doc_tabs_->currentIndex() != current) {
        window.doc_tabs_->setCurrentIndex(current);
    }
    if (!hidden) {
        window.doc_tabs_->updateGeometry();   // o Qt não avisa: medida sem abas, a barra ficaria com altura zero
    }
}

FloatingCanvasHost* FloatingCanvasController::EnsureHost(StartMain& window, int index) {
    auto& doc = window.docs_[index];
    if (doc.floating_host) {
        return doc.floating_host;
    }
    // Filho da StartMain: morre com ela e continua achavel por findChildren.
    auto* host = new FloatingCanvasHost(&window, &window);
    QObject::connect(host, &FloatingCanvasHost::dockRequested, &window, [&window, host]() {
        const int host_index = IndexOfHost(window, host);
        if (host_index >= 0) {
            window.DockDocument(host_index);
        }
    });
    QObject::connect(host, &FloatingCanvasHost::activated, &window, [&window, host]() {
        ActivateHost(window, host);
    });
    QObject::connect(host, &FloatingCanvasHost::closeRequested, &window, [&window, host]() {
        const int host_index = IndexOfHost(window, host);
        if (host_index >= 0) {
            window.OnTabCloseRequested(host_index);
        }
    });

    if (window.last_floating_geometry_.isValid()) {
        int open_hosts = 0;
        for (const auto& other : window.docs_) {
            if (other.floating) {
                ++open_hosts;
            }
        }
        const int cascade = FloatingCanvasHost::kCascadeOffsetPx * open_hosts;
        host->setGeometry(window.last_floating_geometry_.translated(cascade, cascade));
    } else if (host->width() < FloatingCanvasHost::kMinHostSidePx ||
               host->height() < FloatingCanvasHost::kMinHostSidePx) {
        const QRect slot_geom = window.canvas_slot_->geometry();
        host->resize(std::max(FloatingCanvasHost::kMinHostWidthPx, slot_geom.width()),
                     std::max(FloatingCanvasHost::kMinHostHeightPx, slot_geom.height()));
    }
    doc.floating_host = host;
    return host;
}

void FloatingCanvasController::MoveCanvasToMain(StartMain& window) {
    auto* canvas = window.canvas_widget_;
    if (auto* host = qobject_cast<FloatingCanvasHost*>(canvas->window())) {
        host->DetachCanvas();
    }
    // O QVBoxLayout do slot readota o widget; o layout da janela flutuante o solta sozinho.
    canvas->setParent(window.canvas_slot_);
    if (auto* slot_layout = qobject_cast<QVBoxLayout*>(window.canvas_slot_->layout())) {
        slot_layout->addWidget(canvas, 1);
    }
    canvas->show();
}

void FloatingCanvasController::UpdateMainArea(StartMain& window) {
    const bool live_in_main = window.canvas_widget_->parentWidget() == window.canvas_slot_;
    const bool any_docked = VisibleTabCount(window) > 0;
    window.canvas_placeholder_->setVisible(!live_in_main && !any_docked);
    window.canvas_main_snapshot_->setVisible(!live_in_main && any_docked);
    if (live_in_main || !any_docked) {
        return;
    }
    const int main_index = IndexOfCanvas(window, window.main_doc_.lock().get());
    if (main_index < 0 || window.docs_[main_index].floating) {
        // O retrato antigo e de um documento que ja nao mora aqui.
        window.canvas_main_snapshot_->ClearSnapshot();
        window.canvas_main_snapshot_->SetHint(UiText::tr("Clique para editar os documentos encaixados"));
        return;
    }
    window.canvas_main_snapshot_->SetHint(
        UiText::tr("Clique para editar «%1»").arg(window.docs_[main_index].title));
}

void FloatingCanvasController::NotifyChanged(StartMain& window) {
    emit window.floatingCanvasChanged(window.IsCanvasFloating());
    if (!window.is_restoring_layout_) {
        window.layout_store_.ScheduleSave();
    }
}

void FloatingCanvasController::PlaceCanvasForDocument(StartMain& window, int index) {
    if (!window.canvas_widget_ || !window.canvas_slot_ ||
        !IsValidIndex(index, window.docs_.size())) {
        return;
    }
    auto* canvas = window.canvas_widget_;
    const auto& doc = window.docs_[index];
    FloatingCanvasHost* target = doc.floating ? doc.floating_host : nullptr;
    auto* from = qobject_cast<FloatingCanvasHost*>(canvas->window());

    if (target != from) {
        // Quem perde o canvas guarda retrato + vista. Documento fechado nao deixa retrato.
        const bool leaving_alive = IndexOfCanvas(window, window.canvas_.get()) >= 0;
        const QPixmap snapshot = leaving_alive ? canvas->grab() : QPixmap();
        const ViewState leaving_view = canvas->GetViewState();
        if (from) {
            from->SaveView(leaving_view);
            from->ShowSnapshot(snapshot);
        } else {
            window.main_view_ = leaving_view;
            window.canvas_main_snapshot_->SetSnapshot(snapshot);
        }

        if (target) {
            target->AttachCanvas(canvas);
            target->raise();
            if (target->SavedView()) {
                canvas->ApplyViewState(*target->SavedView());
            }
        } else {
            MoveCanvasToMain(window);
            canvas->ApplyViewState(window.main_view_);
        }
        // A vista trocada traz o seu preto e branco (F28): o item do menu acompanha.
        emit window.grayscaleViewChanged(canvas->IsGrayscaleView());
    }
    if (!target) {
        window.main_doc_ = doc.canvas;
    }
    UpdateMainArea(window);
    emit window.floatingCanvasChanged(doc.floating);
}

bool FloatingCanvasController::FloatDocument(StartMain& window, int index) {
    if (!window.canvas_widget_ || !window.canvas_slot_ || !window.doc_tabs_ ||
        !IsValidIndex(index, window.docs_.size()) || window.docs_[index].floating) {
        return false;
    }
    // A aba destacada vira a ativa: o canvas vivo vai junto com ela para a nova janela.
    if (window.doc_tabs_->currentIndex() != index) {
        window.doc_tabs_->setCurrentIndex(index);
    }
    auto* canvas = window.canvas_widget_;
    FloatingCanvasHost* host = EnsureHost(window, index);
    auto& doc = window.docs_[index];
    doc.floating = true;
    host->SetDocumentTitle(window.doc_tabs_->tabText(index));
    SetTabHidden(window, index, true);

    // A area central passa a representar a aba encaixada mais proxima (se houver).
    window.main_view_ = canvas->GetViewState();
    window.canvas_main_snapshot_->ClearSnapshot();
    const int neighbor = NearestVisibleTab(window, index);
    if (neighbor >= 0) {
        window.main_doc_ = window.docs_[neighbor].canvas;
    } else {
        window.main_doc_.reset();
    }

    host->AttachCanvas(canvas);
    UpdateMainArea(window);
    host->show();
    host->raise();
    host->activateWindow();
    canvas->show();
    canvas->setFocus(Qt::OtherFocusReason);
    canvas->RecompositeAll();
    NotifyChanged(window);
    return true;
}

void FloatingCanvasController::DockDocument(StartMain& window, int index) {
    if (!window.canvas_widget_ || !IsValidIndex(index, window.docs_.size()) ||
        !window.docs_[index].floating) {
        return;
    }
    auto& doc = window.docs_[index];
    FloatingCanvasHost* host = doc.floating_host;
    doc.floating = false;
    SetTabHidden(window, index, false);

    if (host && host->IsAttached()) {
        // Documento ativo: o canvas volta para a area central levando a vista dele (como na F11).
        MoveCanvasToMain(window);
        window.main_doc_ = doc.canvas;
        window.canvas_widget_->setFocus(Qt::OtherFocusReason);
        window.canvas_widget_->RecompositeAll();
    }
    if (host) {
        if (host->isVisible()) {
            window.last_floating_geometry_ = host->geometry();
        }
        host->hide();
    }
    UpdateMainArea(window);
    NotifyChanged(window);
}

void FloatingCanvasController::DockAll(StartMain& window) {
    for (size_t i = 0; i < window.docs_.size(); ++i) {
        DockDocument(window, static_cast<int>(i));
    }
}

void FloatingCanvasController::ForgetDocument(StartMain& window, int index) {
    if (!IsValidIndex(index, window.docs_.size())) {
        return;
    }
    auto& doc = window.docs_[index];
    FloatingCanvasHost* host = doc.floating_host;
    if (doc.floating && window.doc_tabs_) {
        SetTabHidden(window, index, false);
    }
    doc.floating = false;
    doc.floating_host = nullptr;
    if (!host) {
        return;
    }
    // Destruir a janela com o canvas dentro destruiria o UNICO CanvasWidget: tira antes.
    if (window.canvas_widget_ && window.canvas_widget_->window() == host) {
        MoveCanvasToMain(window);
    }
    host->hide();
    host->deleteLater();
    UpdateMainArea(window);
}

int FloatingCanvasController::PickIndexAfterClose(const StartMain& window, int closed_index,
                                                  int active_before) {
    const int count = static_cast<int>(window.docs_.size());
    if (count <= 0) {
        return -1;
    }
    // Fechar outra aba nao arranca o usuario de uma janela flutuante em que ele esta editando.
    if (active_before >= 0 && active_before != closed_index) {
        const int shifted = active_before > closed_index ? active_before - 1 : active_before;
        if (shifted < count && window.docs_[shifted].floating) {
            return shifted;
        }
    }
    const int candidate = std::clamp(closed_index, 0, count - 1);
    const int visible = NearestVisibleTab(window, candidate);
    return visible >= 0 ? visible : candidate;
}

void FloatingCanvasController::ActivateHost(StartMain& window, FloatingCanvasHost* host) {
    const int index = IndexOfHost(window, host);
    if (index < 0 || !window.docs_[index].floating || !window.doc_tabs_) {
        return;
    }
    if (window.doc_tabs_->currentIndex() != index) {
        window.doc_tabs_->setCurrentIndex(index);
    }
}

void FloatingCanvasController::ActivateMainArea(StartMain& window) {
    if (!window.doc_tabs_) {
        return;
    }
    int index = IndexOfCanvas(window, window.main_doc_.lock().get());
    if (index < 0 || window.docs_[index].floating) {
        index = NearestVisibleTab(window, 0);
    }
    if (index >= 0 && window.doc_tabs_->currentIndex() != index) {
        window.doc_tabs_->setCurrentIndex(index);
    }
}

} // namespace Draw
