#pragma once

#include "../../core/canvas/view_state.hpp"
#include <QPixmap>
#include <QIcon>
#include <QWidget>
#include <optional>

class StartMain;

class QLabel;
class QTabBar;
class QToolButton;

namespace Draw {

class CanvasWidget;
class CanvasSnapshotView;

// F11 — janela independente (Qt::Window) que hospeda o MESMO CanvasWidget enquanto ele esta solto.
// Nunca cria um segundo canvas: o widget e reparentado, nao duplicado (G6 = 1).
// F11b — uma janela por DOCUMENTO destacado. Fora de foco, ela mostra o retrato do ultimo quadro
// (CanvasSnapshotView); ao ganhar foco, pede o CanvasWidget vivo de volta (`activated`).
class FloatingCanvasHost : public QWidget {
    Q_OBJECT

public:
    static constexpr int kHeaderHeight = 26;
    static constexpr int kDefaultWidthGap = 40;
    static constexpr int kDefaultHeightGap = 80;
    static constexpr int kTabTearOffMarginPx = 28;
    static constexpr int kCascadeOffsetPx = 32;
    static constexpr int kMinHostSidePx = 200;      // abaixo disso a janela nasce com o tamanho do slot
    static constexpr int kMinHostWidthPx = 400;
    static constexpr int kMinHostHeightPx = 300;

    explicit FloatingCanvasHost(StartMain* owner, QWidget* parent = nullptr);
    ~FloatingCanvasHost() override = default;

    // Reparenta o canvas para dentro (ou para fora) da janela flutuante. Nao destroi nada.
    void AttachCanvas(CanvasWidget* canvas);
    void DetachCanvas();
    // Solta a referencia ao canvas vivo e passa a exibir o retrato (ja reparentado pelo chamador).
    void ShowSnapshot(const QPixmap& snapshot);
    void SetDocumentTitle(const QString& title);
    // Vista (zoom/pan/rotacao/espelho) do documento nesta janela, guardada quando o canvas sai.
    void SaveView(const ViewState& view) { saved_view_ = view; }
    [[nodiscard]] const std::optional<ViewState>& SavedView() const noexcept { return saved_view_; }
    [[nodiscard]] bool IsAttached() const noexcept { return attached_canvas_ != nullptr; }
    [[nodiscard]] CanvasWidget* AttachedCanvas() const noexcept { return attached_canvas_; }
    [[nodiscard]] StartMain* Owner() const noexcept { return owner_; }

    // Resolve a janela dona de um widget que pode estar no layout principal OU flutuando.
    // Centralizado aqui para KeymapManager e CanvasDropHandler nao divergirem.
    [[nodiscard]] static StartMain* OwnerOf(const QWidget* widget);
    // A janela flutuante do `owner` esta ativa no sistema? (atalhos devem continuar valendo)
    [[nodiscard]] static bool IsOwnedWindowActive(const StartMain* owner);
    // Permite destacar a aba arrastada para fora da barra de abas (ou pelo menu de contexto).
    static void InstallTabTearOff(QTabBar* tabs, StartMain* owner);
    // Botao de barra de titulo (desacoplar/fechar). O icone e desenhado pelo programa (UiIcons): o
    // do estilo do sistema vem vazio nos estilos do Windows.
    static QToolButton* MakeTitleButton(const QIcon& icon, const QString& tooltip, QWidget* parent);

signals:
    // Pedido de reencaixe (botao, duplo clique na alca ou fechar a janela flutuante).
    void dockRequested();
    // Botao × da barra: fechar o DOCUMENTO (pergunta se quer salvar, como Ctrl+W).
    void closeRequested();
    // A janela ganhou foco (ou o retrato foi clicado): ela deve virar a janela viva.
    void activated();

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void BuildHeader();
    Qt::Edges HitTestResizeEdges(const QPoint& pos) const;

    StartMain* owner_ = nullptr;
    CanvasWidget* attached_canvas_ = nullptr;
    QWidget* header_ = nullptr;
    QWidget* body_ = nullptr;
    QLabel* title_label_ = nullptr;
    CanvasSnapshotView* snapshot_ = nullptr;
    std::optional<ViewState> saved_view_;
    bool dragging_ = false;
    QPoint drag_offset_;
};

} // namespace Draw
