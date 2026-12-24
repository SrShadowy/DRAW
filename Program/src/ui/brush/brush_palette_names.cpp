// Rótulos curtos das ferramentas e títulos de categoria da paleta. Membros de BrushPaletteWidget
// separados de brush_palette_widget.cpp para manter o arquivo dentro do teto de linhas.
// Ferramentas Linework usam os nomes do SAI 2 (Pen, Edit, Pressure...), como o usuário as conhece.
#include "brush_palette_widget.hpp"
#include "../common/ui_text.hpp"

namespace Draw {

QString BrushPaletteWidget::GetToolShortName(ToolId id) {
    switch (id) {
    case ToolId::Pen:
        return UiText::tr("Caneta G");
    case ToolId::Airbrush:
        return UiText::tr("Aerógrafo");
    case ToolId::Brush:
        return UiText::tr("Pincel");
    case ToolId::Water:
        return UiText::tr("Água");
    case ToolId::Marker:
        return UiText::tr("Marcador");
    case ToolId::Eraser:
        return UiText::tr("Borracha");
    case ToolId::Blur:
        return UiText::tr("Desfoque");
    case ToolId::Smudge:
        return UiText::tr("Borrão");
    case ToolId::BinaryPen:
        return UiText::tr("Binário");
    case ToolId::Bucket:
        return UiText::tr("Balde");
    case ToolId::Gradient:
        return UiText::tr("Gradiente");
    case ToolId::Crop:
        return UiText::tr("Recorte");
    case ToolId::Eyedropper:
        return UiText::tr("Conta-gotas");
    case ToolId::SelectRect:
        return UiText::tr("Sel.Ret");
    case ToolId::SelectLasso:
        return UiText::tr("Laço");
    case ToolId::SelectWand:
        return UiText::tr("Varinha");
    case ToolId::SelectPen:
        return UiText::tr("Sel.Caneta");
    case ToolId::SelectEraser:
        return UiText::tr("Sel.Borracha");
    case ToolId::Move:
        return UiText::tr("Mover");
    case ToolId::Hand:
        return UiText::tr("Mão");
    case ToolId::Zoom:
        return "Zoom";
    case ToolId::Rotate:
        return UiText::tr("Girar");
    case ToolId::LineworkPen:
        return UiText::tr("Pen");
    case ToolId::LineworkEraser:
        return UiText::tr("Eraser");
    case ToolId::LineworkWeight:
        return UiText::tr("Weight");
    case ToolId::LineworkColor:
        return UiText::tr("Color");
    case ToolId::LineworkEdit:
        return UiText::tr("Edit");
    case ToolId::LineworkPressure:
        return UiText::tr("Pressure");
    case ToolId::LineworkCurve:
        return UiText::tr("Curve");
    case ToolId::LineworkLine:
        return UiText::tr("Line");
    case ToolId::Ruler:
        return UiText::tr("Régua");
    case ToolId::Liquify:
        return UiText::tr("Liquify");
    case ToolId::Shape:
        return UiText::tr("Formas");
    default:
        return UiText::tr("Pincel");
    }
}

QString BrushPaletteWidget::GetCategoryTitle(ToolCategory cat) {
    switch (cat) {
    case ToolCategory::Navigation:
        return UiText::tr("Sub-ferramenta [Navegação]");
    case ToolCategory::Move:
        return UiText::tr("Sub-ferramenta [Mover]");
    case ToolCategory::Selection:
        return UiText::tr("Sub-ferramenta [Seleção]");
    case ToolCategory::Eyedropper:
        return UiText::tr("Sub-ferramenta [Gotas]");
    case ToolCategory::Pen:
        return UiText::tr("Sub-ferramenta [Caneta]");
    case ToolCategory::Pencil:
        return UiText::tr("Sub-ferramenta [Lápis]");
    case ToolCategory::Brush:
        return UiText::tr("Sub-ferramenta [Pincel]");
    case ToolCategory::Airbrush:
        return UiText::tr("Sub-ferramenta [Aerógrafo]");
    case ToolCategory::Blend:
        return UiText::tr("Sub-ferramenta [Borrão]");
    case ToolCategory::Eraser:
        return UiText::tr("Sub-ferramenta [Borracha]");
    case ToolCategory::Fill:
        return UiText::tr("Sub-ferramenta [Preencher]");
    case ToolCategory::Linework:
        return UiText::tr("Sub-ferramenta [Linework]");
    case ToolCategory::Guide:
        return UiText::tr("Sub-ferramenta [Régua]");
    case ToolCategory::Deform:
        return UiText::tr("Sub-ferramenta [Liquify]");
    case ToolCategory::Shape:
        return UiText::tr("Sub-ferramenta [Formas]");
    case ToolCategory::All:
    default:
        return UiText::tr("Sub-ferramentas [Todas]");
    }
}

} // namespace Draw
