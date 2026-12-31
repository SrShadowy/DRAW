#pragma once

// O centro da janela principal montado por zonas (InterfaceSpec): barras, colunas, bordas que abrem
// e o desenho no meio. Trocar de interface é chamar SetSpec com outro valor.
//
// Bordas e gavetas abrem quando a caneta ou o mouse chega perto, nunca com o botão apertado (o traço
// que passa na beirada não pode puxar um painel), e fecham pouco depois de o ponteiro sair.

#include "interface_spec.hpp"
#include "zone_frame.hpp"
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <array>

class QPropertyAnimation;
class QToolButton;
class StartMain;

namespace Draw::Zones {

class PieceBank;

class LiveShell : public QWidget {
    Q_OBJECT

public:
    // Toma o centro da janela. Não tem volta com a janela aberta: o arranjo por painéis encaixados
    // reaparece quando o DRAW abre sem interface pedida.
    static LiveShell* Install(StartMain& window);
    ~LiveShell() override;

    void SetSpec(const InterfaceSpec& spec);
    [[nodiscard]] const InterfaceSpec& Spec() const noexcept { return spec_; }

    // Modo de edição (Criador): tudo à vista, inclusive o que se esconde na borda.
    void SetEditing(bool editing);
    // Tab: recolhe a interface inteira para as bordas e devolve no segundo toque.
    void ToggleImmersive();
    [[nodiscard]] bool IsImmersive() const noexcept { return immersive_; }

    // Leitura para o Criador e para os testes.
    [[nodiscard]] const ZoneFrame& Frame(ZoneId id) const { return *frames_[static_cast<size_t>(id)]; }
    [[nodiscard]] QRect ZoneRect(ZoneId id) const { return targets_[static_cast<size_t>(id)]; }
    [[nodiscard]] QRect PieceRect(ZoneId id, int index) const;
    [[nodiscard]] QRect CenterRect() const noexcept { return center_; }
    [[nodiscard]] bool IsOpen(ZoneId id) const { return open_[static_cast<size_t>(id)]; }
    [[nodiscard]] double FreeShare() const;
    [[nodiscard]] QWidget* OpenPanel() const noexcept { return popup_; }

    // O ponteiro chegou em `pos` (coordenadas daqui). O filtro de eventos chama; os testes também.
    void PointerAt(const QPoint& pos, bool pressed);

signals:
    void interfacePickRequested(QWidget* anchor);
    void immersiveChanged(bool on);
    void laidOut();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    LiveShell(StartMain& window, PieceBank& bank);

    [[nodiscard]] ZoneMode ModeOf(ZoneId id) const;
    [[nodiscard]] bool Hides(ZoneId id) const;
    [[nodiscard]] bool TakesSpace(ZoneId id) const;
    void Rebuild();
    void Relayout();
    void PlaceFixed(QRect& free);
    void PlaceOverlayBars();
    void PlaceOverlayColumns();
    void ApplyGeometry(bool animate);
    [[nodiscard]] QRect HiddenRect(ZoneId id) const;
    void SetOpen(ZoneId id, bool open);
    [[nodiscard]] int DistanceToEdge(ZoneId id, const QPoint& pos) const;
    void UpdateHandles();
    void CloseIfAway();

    void OpenAskedPanel(const QString& id);
    void ShowPanel(const QStringList& ids, QWidget* anchor);
    void ClosePanel();
    [[nodiscard]] QRect PanelRect(const QSize& wanted, QWidget* anchor) const;

    void SetPaintingHidden(bool hidden);
    void HandlePointer(QObject* watched, QEvent* event);

    StartMain& window_;
    PieceBank& bank_;
    InterfaceSpec spec_;
    std::array<ZoneFrame*, kZoneCount> frames_{};
    std::array<QRect, kZoneCount> targets_{};
    std::array<bool, kZoneCount> open_{};
    std::array<QToolButton*, kZoneCount> handles_{};
    std::array<QPropertyAnimation*, kZoneCount> slides_{};
    QRect center_;
    QPointer<QFrame> popup_;
    QStringList popup_ids_;
    ZoneId popup_zone_ = ZoneId::Top1;
    QTimer away_timer_;
    QPoint pointer_{-1, -1};
    bool editing_ = false;
    bool immersive_ = false;
    bool painting_hidden_ = false;
};

} // namespace Draw::Zones
