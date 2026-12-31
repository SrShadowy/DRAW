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

class FloatFrame;
class PanelMover;
class PieceBank;
struct DropTarget;

class LiveShell : public QWidget {
    Q_OBJECT

public:
    // Toma o centro da janela. Em live_shell_install.cpp, como a volta.
    static LiveShell* Install(StartMain& window);
    // Devolve a janela aos painéis encaixados, no arranjo em que estavam. Depois disto a casca não serve
    // mais. Quem chama espera a volta do laço de eventos: o que foi clicado pode ser uma das peças.
    void Uninstall();
    ~LiveShell() override;

    void SetSpec(const InterfaceSpec& spec);
    [[nodiscard]] const InterfaceSpec& Spec() const noexcept { return spec_; }

    // Modo de edição (Criador): tudo à vista, inclusive o que se esconde na borda.
    void SetEditing(bool editing);
    // Mudar um painel de lugar, como o usuário faz arrastando. Avisam por arrangementChanged.
    void DropPanels(const QStringList& ids, const DropTarget& target);
    void FloatPanels(const QStringList& ids, const QRect& rect, bool own_window);
    void ReturnPanels(const QStringList& ids);
    void ResizeColumn(ZoneId id, int px);
    void ResizeLooseColumn(ZoneId id, int px);
    // Enquanto um painel é arrastado, o que se esconde aparece para poder recebê-lo.
    void SetMoving(bool moving);
    // Criador: o DRAW está dentro de outra janela, as janelas separadas aparecem por cima do desenho.
    void KeepFloatsInside() { floats_inside_ = true; }
    // Só o nome mudou (virou uma cópia do usuário): nada é remontado.
    void AdoptIdentity(const InterfaceSpec& spec) { spec_ = spec; }

    // Tab: recolhe a interface inteira para as bordas e devolve no segundo toque.
    void ToggleImmersive();
    [[nodiscard]] bool IsImmersive() const noexcept { return immersive_; }

    // Leitura para o Criador e para os testes.
    [[nodiscard]] const PieceBank& Bank() const noexcept { return bank_; }
    [[nodiscard]] const ZoneFrame& Frame(ZoneId id) const { return *frames_[static_cast<size_t>(id)]; }
    [[nodiscard]] QRect ZoneRect(ZoneId id) const { return targets_[static_cast<size_t>(id)]; }
    [[nodiscard]] const std::vector<FloatFrame*>& Floats() const noexcept { return floats_; }
    // De onde o painel arrastado sai e o tamanho que ele teria solto.
    [[nodiscard]] QRect PanelsRect(const QStringList& ids) const;
    [[nodiscard]] QRect PieceRect(ZoneId id, int index) const;
    [[nodiscard]] QRect CenterRect() const noexcept { return center_; }
    [[nodiscard]] bool IsOpen(ZoneId id) const { return open_[static_cast<size_t>(id)]; }
    [[nodiscard]] double FreeShare() const;
    [[nodiscard]] QWidget* OpenPanel() const noexcept { return popup_; }

    // O ponteiro chegou em `pos` (coordenadas daqui). O filtro de eventos chama; os testes também.
    void PointerAt(const QPoint& pos, bool pressed);

signals:
    void interfacePickRequested(QWidget* anchor);
    void themeSwitchRequested(QWidget* button);
    void immersiveChanged(bool on);
    void laidOut();
    void arrangementChanged();   // o usuário mudou a montagem com a janela aberta

protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // Na janelinha: os painéis que ela mostrava, para reconhecê-la na montagem seguinte.
    static constexpr char kGroupProperty[] = "floatGroup";

    LiveShell(StartMain& window, PieceBank& bank);

    [[nodiscard]] ZoneMode ModeOf(ZoneId id) const;
    [[nodiscard]] PinState PinOf(ZoneId id) const;
    void TogglePin(ZoneId id);
    [[nodiscard]] bool CanvasIsAway() const;
    [[nodiscard]] bool Hides(ZoneId id) const;
    [[nodiscard]] bool TakesSpace(ZoneId id) const;
    void Rebuild();
    void Relayout();
    void FollowTool();
    void PlaceZones();
    void PlaceFixed(QRect& free);
    void PlaceOverlayBars();
    void PlaceOverlayColumns();
    void ApplyGeometry(bool animate);
    [[nodiscard]] QRect HiddenRect(ZoneId id) const;
    // O desenho sem as réguas: o que abre por cima dele fica ao lado delas, nunca em cima.
    [[nodiscard]] QRect BesideRulers() const;
    void FollowRulers();   // foram ligadas ou desligadas
    [[nodiscard]] bool IsOnRuler(const QWidget& target, const QPoint& pos) const;
    void CloseAll();
    void SetOpen(ZoneId id, bool open);
    [[nodiscard]] int DistanceToEdge(ZoneId id, const QPoint& pos) const;
    void UpdateHandles();
    void CloseIfAway();

    // live_shell_arrange.cpp
    void ConnectFrame(ZoneFrame& frame);
    void WatchPanel(QWidget* grip, const QString& id);
    void WatchColorTabs();
    void Arrange(InterfaceSpec next);
    void FloatFromButton(const QString& id);
    void ClosePanelAt(const QString& id);
    void ReopenPanel(const QString& id);
    QHash<QString, int> closed_at_;   // a posição na coluna; reaberto o DRAW, volta no fim dela
    void OfferPanelMenu(const QString& id, const QPoint& global_pos);
    void KeepHeights(const PanelHeights& heights);
    [[nodiscard]] FloatFrame* MakeFloat(bool own_window);
    void RebuildFloats();
    void PlaceFloats();
    void BringFloatForward(const QWidget& touched);
    [[nodiscard]] bool LivesHidden() const;   // interface só de bordas e gavetas
    void PlaceOwnWindow(FloatFrame& frame, const QRect& rect) const;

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
    std::vector<FloatFrame*> floats_;   // na ordem de spec_.floating
    PanelMover* mover_ = nullptr;
    QRect center_;
    QRect beside_rulers_;   // center_ sem as réguas
    QPointer<QFrame> popup_;
    QStringList popup_ids_;
    ZoneId popup_zone_ = ZoneId::Top1;
    QTimer away_timer_;
    QPoint pointer_{-1, -1};
    bool editing_ = false;
    bool moving_ = false;
    bool floats_inside_ = false;
    bool immersive_ = false;
    bool painting_hidden_ = false;
    bool floats_hidden_ = false;   // recolhidas pelo Tab
};

} // namespace Draw::Zones
