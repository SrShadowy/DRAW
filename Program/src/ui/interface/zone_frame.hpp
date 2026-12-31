#pragma once

// Uma zona na tela: a moldura e as peças que ela mostra. Decide sozinha o que não cabe: na barra, as
// últimas peças vão para o botão "»"; na coluna, as ferramentas perdem o nome e o resto rola.

#include "interface_spec.hpp"
#include <QFrame>
#include <QPointer>
#include <vector>

class QBoxLayout;
class QScrollArea;
class QToolButton;

namespace Draw::Zones {

class PieceBank;

class ZoneFrame : public QFrame {
    Q_OBJECT

public:
    ZoneFrame(ZoneId id, PieceBank& bank, QWidget* parent);

    [[nodiscard]] ZoneId Id() const noexcept { return id_; }
    void SetContents(const ZoneSpec& zone, bool tool_names);
    // Devolve as peças ao banco.
    void Clear();
    // Solta (cantos redondos e sombra leve) ou encostada.
    void SetOverlay(bool overlay);
    // Altura da barra / largura da coluna: a pedida, ou mais quando a peça de verdade não cabe nela.
    [[nodiscard]] int Thickness() const;
    // Comprimento que as peças pedem (largura da barra solta, altura da coluna solta).
    [[nodiscard]] int WantedLength() const;
    [[nodiscard]] bool Stretches() const;
    // Depois do tamanho final: o que não cabe sai para o "»".
    void FitContents();

    struct ShownPiece {
        QString id;
        QPointer<QWidget> widget;
        bool as_button = false;
        bool shown = true;
    };
    [[nodiscard]] const std::vector<ShownPiece>& Pieces() const noexcept { return shown_; }
    [[nodiscard]] QStringList OverflowPieces() const;
    // Quanto falta de altura para a coluna não precisar rolar (0 = cabe).
    [[nodiscard]] int MissingHeight() const;
    [[nodiscard]] bool ToolNamesDropped() const noexcept { return names_dropped_; }

signals:
    void panelRequested(const QString& id, QWidget* anchor);
    void overflowRequested(const QStringList& ids, QWidget* anchor);

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    [[nodiscard]] bool ShowsAsButton(const PieceInfo& info) const;
    [[nodiscard]] bool HasElasticPiece() const;
    void AddPiece(const QString& id);
    [[nodiscard]] QWidget* WrapPanel(const PieceInfo& info, QWidget* content);
    void ApplyPieceStyle();
    void FitBar();
    void FitColumn();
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
    std::vector<ShownPiece> shown_;
    std::vector<QPointer<QWidget>> borrowed_;
};

} // namespace Draw::Zones
