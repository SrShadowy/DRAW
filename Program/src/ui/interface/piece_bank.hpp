#pragma once

// Tira da janela principal os painéis e barras de verdade e os empresta às zonas. Cada widget tem
// UM dono por vez: quem pede leva, quem termina devolve (Park). Nada é recriado: o painel de camadas
// da zona é o mesmo objeto que a janela já conhece.

#include <QHash>
#include <QObject>
#include <QSizePolicy>
#include <QString>
#include <QTimer>

class QDockWidget;
class QMenuBar;
class QStatusBar;
class QTabBar;
class QTabWidget;
class QWidget;
class StartMain;

namespace Draw {
class ColorPaletteWidget;
}

namespace Draw::Zones {

struct InterfaceSpec;

class PieceBank : public QObject {
    Q_OBJECT

public:
    // Depois disto a janela fica sem centro e sem painéis encaixados: quem chama põe o novo centro.
    explicit PieceBank(StartMain& window);
    ~PieceBank() override;

    // O contrário do construtor, com todas as peças já estacionadas: a janela volta a ter o centro, as
    // barras e os painéis dela. As peças feitas aqui e o centro que sai ficam com `leaving`, que o Qt apaga.
    void GiveBack(QWidget& leaving);

    // O widget da peça, sem dono de layout. nullptr para espaço e para id desconhecido.
    [[nodiscard]] QWidget* Take(const QString& id);
    void Park(QWidget* widget);
    // Serve para a ferramenta em uso? A que não serve fica no lugar dela, escondida.
    [[nodiscard]] bool IsInUse(const QString& id) const;
    [[nodiscard]] QWidget* CanvasSlot() const noexcept { return canvas_slot_; }
    // Navegador e Recentes são abas da Cor; viram peça à parte só quando a interface pede.
    void PrepareFor(const InterfaceSpec& spec);
    [[nodiscard]] QTabBar* ColorTabBar() const;
    // A peça que mora naquela aba da Cor; vazio na roda, que não sai.
    [[nodiscard]] QString PieceOfColorTab(int tab) const;
    void ShowColorTab(const QString& id);
    [[nodiscard]] static bool LeavesColorPanel(const QString& id);

signals:
    // Alguém abriu um painel pelo menu Painéis da janela.
    void panelAsked(const QString& id);
    void interfacePickRequested(QWidget* anchor);
    void themeSwitchRequested(QWidget* button);   // quem monta a janela decide: a do Criador é só amostra
    void immersiveRequested();
    void piecesInUseChanged();   // outra ferramenta: há peça para mostrar, esconder ou mudar de tamanho

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void TakeFrameBars();
    void TakeDocks();
    void UseCleanTabs();
    void SortColorTabs(const QStringList& order);
    void UseCleanPanels();   // os visuais que a janela encaixada não liga
    // piece_bank_return.cpp
    void LeaveCleanPanels();
    void ReturnColorTabs();
    void ReturnDocks();
    void ReturnFrameBars();
    void ReturnCenter();
    // piece_bank_own.cpp
    [[nodiscard]] QWidget* MakeOwnPiece(const QString& id);
    [[nodiscard]] QWidget* MakeProgramPiece(const QString& id);
    [[nodiscard]] QWidget* MakeStrokePiece(const QString& id);   // os ajustes e as ajudas do traço
    [[nodiscard]] QWidget* MakeToolPiece(const QString& id);

    StartMain& window_;
    QWidget* parking_ = nullptr;
    QWidget* old_center_ = nullptr;   // o centro da janela encaixada, vazio enquanto as zonas estão
    QWidget* canvas_slot_ = nullptr;
    QMenuBar* menu_bar_ = nullptr;
    QTabWidget* color_tabs_ = nullptr;
    QWidget* navigator_ = nullptr;
    ColorPaletteWidget* recent_colors_ = nullptr;
    QString navigator_title_;
    QString gray_title_;   // o nome da aba de cinza na janela encaixada
    QSizePolicy tabs_policy_;   // o das abas de documento: as zonas mudam
    bool tabs_expanding_ = false;
    bool tabs_draw_base_ = false;
    bool native_menu_bar_ = false;
    QHash<QString, QWidget*> pieces_;
    QHash<QObject*, QString> dock_pieces_;
    QTimer pieces_changed_;   // junta os avisos da mesma troca de ferramenta
};

} // namespace Draw::Zones
