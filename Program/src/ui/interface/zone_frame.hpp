#pragma once

// Uma zona na tela: a moldura e as peças que ela mostra. Decide sozinha o que não cabe: na barra, as
// últimas peças vão para o botão "»"; na coluna, as ferramentas perdem o nome e o resto rola.

#include "interface_spec.hpp"
#include "panel_box.hpp"
#include "panel_stack.hpp"
#include <QFrame>
#include <QPointer>
#include <vector>

class QBoxLayout;
class QScrollArea;
class QToolButton;

namespace Draw::Zones {

class DragStrip;
class PieceBank;

// Folgas que a montagem e a conta de tamanho usam juntas.
inline constexpr int kBarSideMarginPx = 6;
inline constexpr int kColumnMarginPx = 4;
inline constexpr int kGapPx = 6;
inline constexpr int kOverlayMarginPx = 6;
inline constexpr int kMoreButtonWidthPx = 40;

// Peça que ocupa o que sobrar, em vez de ter um tamanho só dela.
[[nodiscard]] bool IsElastic(const QString& id);

class ZoneFrame : public QFrame {
    Q_OBJECT

public:
    ZoneFrame(ZoneId id, PieceBank& bank, QWidget* parent);

    [[nodiscard]] ZoneId Id() const noexcept { return id_; }
    void SetContents(const InterfaceSpec& spec);
    void SetSize(int px) { zone_.size = px; }
    void SetColumnHeight(int px) { zone_.height = px; }
    // Altura da coluna solta, no espaço que há para ela.
    [[nodiscard]] int LooseHeight(int room) const;
    // Devolve as peças ao banco.
    void Clear();
    void SetPin(PinState state);
    [[nodiscard]] PinState Pin() const noexcept { return pin_state_; }
    // Solta (cantos redondos e sombra leve) ou encostada.
    void SetOverlay(bool overlay);
    // Altura da barra / largura da coluna: a pedida, ou mais quando a peça de verdade não cabe nela.
    [[nodiscard]] int Thickness() const;
    // Comprimento que as peças pedem (largura da barra solta, altura da coluna solta).
    [[nodiscard]] int WantedLength() const;
    [[nodiscard]] int FavoritesLength() const;   // fora do WantedLength: eles só ficam com a sobra
    // O comprimento da barra solta no espaço que há: sem lugar, os botões que têm ícone largam o nome.
    [[nodiscard]] int LooseLength(int room);
    [[nodiscard]] bool Stretches() const;
    // Algum painel aberto dentro dela (e não só o botão dele).
    [[nodiscard]] bool HoldsPanels() const;
    // Depois do tamanho final: o que não cabe sai para o "»".
    void FitContents();

    struct ShownPiece {
        QString id;
        QPointer<QWidget> widget;
        bool as_button = false;
        bool shown = true;
        bool tabbed = false;   // na mesma caixa da peça anterior
        bool idle = false;     // não serve para a ferramenta em uso: nem na barra, nem no "»"
    };
    [[nodiscard]] const std::vector<ShownPiece>& Pieces() const noexcept { return shown_; }
    [[nodiscard]] QStringList OverflowPieces() const;
    // Quanto falta de altura para a coluna não precisar rolar (0 = cabe).
    [[nodiscard]] int MissingHeight() const;
    [[nodiscard]] bool ToolNamesDropped() const noexcept { return names_dropped_; }

signals:
    void panelRequested(const QString& id, QWidget* anchor);
    void overflowRequested(const QStringList& ids, QWidget* anchor);
    void gripMade(QWidget* grip, const QString& id);
    void floatRequested(const QString& id);
    void closeRequested(const QString& id);
    void menuRequested(const QString& id, const QPoint& global_pos);
    void heightsChanged(const PanelHeights& heights);
    // A beirada da coluna: largura pedida, enquanto arrasta e ao soltar.
    void widthDragged(int px);
    void widthSettled();
    // O mesmo para a altura, nas colunas de painéis soltas sobre o desenho.
    void heightDragged(int px);
    void pinToggled();

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    [[nodiscard]] bool ShowsAsButton(const PieceInfo& info) const;
    [[nodiscard]] bool HasElasticPiece() const;
    // Com os pincéis ou o + ao lado, as abas pegam só o que precisam.
    [[nodiscard]] bool TabsHugContents() const;
    [[nodiscard]] int RoomFor(const ShownPiece& piece) const;   // largura que a peça pede à barra
    void AddPiece(const QString& id, const InterfaceSpec& spec);
    void AddButton(const PieceInfo& info, const QString& id);
    void MakeWidthStrip();
    void MakePin();
    [[nodiscard]] int PinLength() const;
    [[nodiscard]] DragStrip* MakeHeightStrip(int direction);
    void PlaceStrips();
    void ApplyPieceStyle();
    void FitBar();
    void FitColumn();
    void HideIdlePieces();
    [[nodiscard]] int ColumnHeight() const;

    ZoneId id_;
    PieceBank& bank_;
    ZoneSpec zone_;
    bool overlay_ = false;
    bool tool_names_ = true;
    bool names_dropped_ = false;
    QScrollArea* scroll_ = nullptr;   // só nas colunas
    QWidget* content_ = nullptr;
    QBoxLayout* layout_ = nullptr;
    QToolButton* more_ = nullptr;
    QToolButton* pin_ = nullptr;   // vale quando a zona não tem o cabeçalho de um painel
    PinState pin_state_ = PinState::None;
    PanelStack* stack_ = nullptr;
    DragStrip* width_strip_ = nullptr;   // só nas colunas
    DragStrip* top_strip_ = nullptr;
    DragStrip* bottom_strip_ = nullptr;
    int width_at_start_ = 0;
    int height_at_start_ = 0;
    std::vector<ShownPiece> shown_;
    std::vector<QPointer<QWidget>> borrowed_;
};

} // namespace Draw::Zones
