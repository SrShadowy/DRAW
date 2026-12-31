// HistoryManager: os passos que só trocam uma propriedade da camada.

#include "history_manager.hpp"
#include "../base/ui_text_mark.hpp"

namespace Draw {

namespace {

HistoryItem MakePropertyHistoryItem(int layer_id,
                                    const char* description,
                                    LayerPropertyType prop) {
    HistoryItem item;
    item.type = HistoryType::LayerProperty;
    item.description = description;
    item.layer_id = layer_id;
    item.property_change.prop = prop;
    return item;
}

} // namespace

void HistoryManager::RecordOpacity(int layer_id, float old_op, float new_op) {
    HistoryItem item = MakePropertyHistoryItem(layer_id, DRAW_UI_TEXT("Draw::UiText", "Opacidade da Camada"), LayerPropertyType::Opacity);
    item.property_change.old_opacity = old_op;
    item.property_change.new_opacity = new_op;
    Push(std::move(item));
}

void HistoryManager::RecordBlendMode(int layer_id, BlendMode old_b, BlendMode new_b, bool old_isolated,
                                     bool new_isolated) {
    HistoryItem item = MakePropertyHistoryItem(layer_id, DRAW_UI_TEXT("Draw::UiText", "Modo de Mesclagem"), LayerPropertyType::BlendMode);
    item.property_change.old_blend = old_b;
    item.property_change.new_blend = new_b;
    item.property_change.old_bool = old_isolated;
    item.property_change.new_bool = new_isolated;
    Push(std::move(item));
}

void HistoryManager::RecordVisibility(int layer_id, bool old_v, bool new_v) {
    HistoryItem item = MakePropertyHistoryItem(layer_id, DRAW_UI_TEXT("Draw::UiText", "Visibilidade da Camada"), LayerPropertyType::Visibility);
    item.property_change.old_bool = old_v;
    item.property_change.new_bool = new_v;
    Push(std::move(item));
}

void HistoryManager::RecordClipping(int layer_id, bool old_c, bool new_c) {
    HistoryItem item = MakePropertyHistoryItem(
        layer_id, DRAW_UI_TEXT("Draw::UiText", "Recorte da Camada (Clipping)"), LayerPropertyType::Clipping);
    item.property_change.old_bool = old_c;
    item.property_change.new_bool = new_c;
    Push(std::move(item));
}

void HistoryManager::RecordLockAlpha(int layer_id, bool old_l, bool new_l) {
    HistoryItem item = MakePropertyHistoryItem(
        layer_id, DRAW_UI_TEXT("Draw::UiText", "Trava de Transparência"), LayerPropertyType::LockTransparency);
    item.property_change.old_bool = old_l;
    item.property_change.new_bool = new_l;
    Push(std::move(item));
}

void HistoryManager::RecordLocked(int layer_id, bool old_l, bool new_l) {
    HistoryItem item = MakePropertyHistoryItem(layer_id, DRAW_UI_TEXT("Draw::UiText", "Trava da Camada"), LayerPropertyType::Locked);
    item.property_change.old_bool = old_l;
    item.property_change.new_bool = new_l;
    Push(std::move(item));
}

void HistoryManager::RecordReference(int layer_id, bool old_r, bool new_r) {
    HistoryItem item = MakePropertyHistoryItem(
        layer_id, DRAW_UI_TEXT("Draw::UiText", "Camada de Referência"), LayerPropertyType::Reference);
    item.property_change.old_bool = old_r;
    item.property_change.new_bool = new_r;
    Push(std::move(item));
}

void HistoryManager::RecordRenameLayer(int layer_id, std::string old_name, std::string new_name) {
    HistoryItem item = MakePropertyHistoryItem(layer_id, DRAW_UI_TEXT("Draw::UiText", "Renomear Camada"), LayerPropertyType::Name);
    item.property_change.old_name = std::move(old_name);
    item.property_change.new_name = std::move(new_name);
    Push(std::move(item));
}

void HistoryManager::RecordLayerColorEnabled(int layer_id, bool old_val, bool new_val) {
    HistoryItem item = MakePropertyHistoryItem(
        layer_id, DRAW_UI_TEXT("Draw::UiText", "Alterar Cor da Camada"), LayerPropertyType::LayerColorEnabled);
    item.property_change.old_bool = old_val;
    item.property_change.new_bool = new_val;
    Push(std::move(item));
}

void HistoryManager::RecordLayerColor(int layer_id,
                                      Color32 old_c,
                                      Color32 new_c,
                                      Color32 old_sub,
                                      Color32 new_sub) {
    HistoryItem item = MakePropertyHistoryItem(
        layer_id, DRAW_UI_TEXT("Draw::UiText", "Cores de Efeito da Camada"), LayerPropertyType::LayerColorChange);
    item.property_change.old_color = old_c;
    item.property_change.new_color = new_c;
    item.property_change.old_sub_color = old_sub;
    item.property_change.new_sub_color = new_sub;
    Push(std::move(item));
}

void HistoryManager::RecordBorder(int layer_id,
                                  const BorderEffect& old_border,
                                  const BorderEffect& new_border) {
    HistoryItem item = MakePropertyHistoryItem(
        layer_id, DRAW_UI_TEXT("Draw::UiText", "Contorno do Grupo"), LayerPropertyType::Border);
    item.property_change.old_border = old_border;
    item.property_change.new_border = new_border;
    Push(std::move(item));
}

} // namespace Draw
