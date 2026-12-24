// Rótulos curtos das ferramentas e títulos de categoria da paleta. Membros de BrushPaletteWidget
// separados de brush_palette_widget.cpp para manter o arquivo dentro do teto de linhas.
// Ferramentas Linework usam os nomes do SAI 2 (Pen, Edit, Pressure...), como o usuário as conhece.
#include "brush_palette_widget.hpp"

namespace Draw {

QString BrushPaletteWidget::GetToolShortName(ToolId id) {
    switch (id) {
    case ToolId::Pen:
        return "Caneta G";
    case ToolId::Airbrush:
        return "Aerógrafo";
    case ToolId::Brush:
        return "Pincel";
    case ToolId::Water:
        return "Água";
    case ToolId::Marker:
        return "Marcador";
    case ToolId::Eraser:
        return "Borracha";
    case ToolId::Blur:
        return "Desfoque";
    case ToolId::Smudge:
        return "Borrão";
    case ToolId::BinaryPen:
        return "Binário";
    case ToolId::Bucket:
        return "Balde";
    case ToolId::Gradient:
        return "Gradiente";
    case ToolId::Crop:
        return "Recorte";
    case ToolId::Eyedropper:
        return "Conta-gotas";
    case ToolId::SelectRect:
        return "Sel.Ret";
    case ToolId::SelectLasso:
        return "Laço";
    case ToolId::SelectWand:
        return "Varinha";
    case ToolId::SelectPen:
        return "Sel.Caneta";
    case ToolId::SelectEraser:
        return "Sel.Borracha";
    case ToolId::Move:
        return "Mover";
    case ToolId::Hand:
        return "Mão";
    case ToolId::Zoom:
        return "Zoom";
    case ToolId::Rotate:
        return "Girar";
    case ToolId::LineworkPen:
        return "Pen";
    case ToolId::LineworkEraser:
        return "Eraser";
    case ToolId::LineworkWeight:
        return "Weight";
    case ToolId::LineworkColor:
        return "Color";
    case ToolId::LineworkEdit:
        return "Edit";
    case ToolId::LineworkPressure:
        return "Pressure";
    case ToolId::LineworkCurve:
        return "Curve";
    case ToolId::LineworkLine:
        return "Line";
    case ToolId::Ruler:
        return "Régua";
    case ToolId::Liquify:
        return "Liquify";
    case ToolId::Shape:
        return "Formas";
    default:
        return "Pincel";
    }
}

QString BrushPaletteWidget::GetCategoryTitle(ToolCategory cat) {
    switch (cat) {
    case ToolCategory::Navigation:
        return "Sub-ferramenta [Navegação]";
    case ToolCategory::Move:
        return "Sub-ferramenta [Mover]";
    case ToolCategory::Selection:
        return "Sub-ferramenta [Seleção]";
    case ToolCategory::Eyedropper:
        return "Sub-ferramenta [Gotas]";
    case ToolCategory::Pen:
        return "Sub-ferramenta [Caneta]";
    case ToolCategory::Pencil:
        return "Sub-ferramenta [Lápis]";
    case ToolCategory::Brush:
        return "Sub-ferramenta [Pincel]";
    case ToolCategory::Airbrush:
        return "Sub-ferramenta [Aerógrafo]";
    case ToolCategory::Blend:
        return "Sub-ferramenta [Borrão]";
    case ToolCategory::Eraser:
        return "Sub-ferramenta [Borracha]";
    case ToolCategory::Fill:
        return "Sub-ferramenta [Preencher]";
    case ToolCategory::Linework:
        return "Sub-ferramenta [Linework]";
    case ToolCategory::Guide:
        return "Sub-ferramenta [Régua]";
    case ToolCategory::Deform:
        return "Sub-ferramenta [Liquify]";
    case ToolCategory::Shape:
        return "Sub-ferramenta [Formas]";
    case ToolCategory::All:
    default:
        return "Sub-ferramentas [Todas]";
    }
}

} // namespace Draw
