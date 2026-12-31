#pragma once

// Arrastar um painel pelo nome (ou pelo botão dele numa coluna estreita): mostra onde ele cairia e,
// ao soltar, pede a mudança à LiveShell. Esc desiste. Não usa o arrastar do sistema: com a caneta e
// no Wayland ele não avisa onde o ponteiro está quando sai da janela.

#include "drop_map.hpp"
#include <QHash>
#include <QObject>
#include <QPointer>
#include <functional>

namespace Draw::Zones {

class DropOverlay;

class PanelMover : public QObject {
    Q_OBJECT

public:
    explicit PanelMover(LiveShell& shell);

    // `pieces` diz o que se arrasta quando o toque começa em tal ponto de `grip`; vazio = nada.
    void Watch(QWidget* grip, std::function<QStringList(const QPoint&)> pieces);
    void Cancel();
    [[nodiscard]] bool IsMoving() const noexcept { return overlay_ != nullptr; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool HandleGrip(QWidget& grip, QEvent& event);
    void Begin(const QPoint& pos);
    void Update(const QPoint& pos);
    void Finish(const QPoint& pos);
    void ShowTabLine();
    [[nodiscard]] QRect GhostAt(const QPoint& pos) const;

    LiveShell& shell_;
    QHash<QObject*, std::function<QStringList(const QPoint&)>> grips_;
    QPointer<QWidget> pressed_grip_;
    QStringList pieces_;
    QPoint pressed_at_;          // na LiveShell
    QPoint hold_;                // do canto do painel até o ponteiro
    QSize size_;
    ZoneRects vacant_{};
    DropTarget target_;
    DropOverlay* overlay_ = nullptr;
    QPointer<QWidget> tab_line_;   // na própria fileira de abas: ela pode estar em outra janela
};

} // namespace Draw::Zones
