// Menu do clique direito no canvas. É o grupo "a folha" do menu Imagem (F51) ao alcance do
// desenho: espelhar e girar o documento, pelo mesmo caminho de `DocumentController::ReorientCanvas`
// — com transação, desfazer e o aviso de "só na sua tela" na sala. A vista (Visualização →
// Espelhar/Girar) continua separada; aqui o pedido é sobre a arte.

#include "startmain.h"
#include "../document/document_controller.hpp"
#include "../theme/theme.hpp"
#include "../theme/fields/menu_field.hpp"
#include <QCoreApplication>
#include <QMenu>
#include <iterator>

namespace {

struct ContextItem {
    const char* text;
    Draw::CanvasOrientation op;
};

// Espelhar primeiro: é o uso mais comum no meio do traço (conferir a composição).
constexpr ContextItem kFlipItems[] = {
    {QT_TRANSLATE_NOOP("CanvasContextMenu", "Espelhar Canvas na Horizontal"), Draw::CanvasOrientation::FlipHorizontal},
    {QT_TRANSLATE_NOOP("CanvasContextMenu", "Espelhar Canvas na Vertical"), Draw::CanvasOrientation::FlipVertical},
};

constexpr ContextItem kRotateItems[] = {
    {QT_TRANSLATE_NOOP("CanvasContextMenu", "Girar Canvas 90° Anti-horário"), Draw::CanvasOrientation::RotateCcw},
    {QT_TRANSLATE_NOOP("CanvasContextMenu", "Girar Canvas 90° Horário"), Draw::CanvasOrientation::RotateCw},
    {QT_TRANSLATE_NOOP("CanvasContextMenu", "Girar Canvas 180°"), Draw::CanvasOrientation::Rotate180},
};

void AppendItems(QMenu& menu, StartMain& window, const ContextItem* items, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        const Draw::CanvasOrientation op = items[i].op;
        QAction* action = menu.addAction(QCoreApplication::translate("CanvasContextMenu", items[i].text));
        QObject::connect(action, &QAction::triggered, &window, [&window, op]() {
            Draw::DocumentController::ReorientCanvas(window, op);
        });
    }
}

} // namespace

void StartMain::ShowCanvasContextMenu(const QPoint& global_pos) {
    if (!ActiveCanvas()) {
        return;
    }
    QMenu menu(this);
    menu.setStyleSheet(Draw::ThemeFields::BuildContextMenuStyle(Draw::Theme::Active()));
    AppendItems(menu, *this, kFlipItems, std::size(kFlipItems));
    menu.addSeparator();
    AppendItems(menu, *this, kRotateItems, std::size(kRotateItems));
    menu.exec(global_pos);
}
