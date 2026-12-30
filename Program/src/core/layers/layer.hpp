#pragma once

#include "../base/types.hpp"
#include "../effects/border_effect.hpp"
#include "../tiles/sparse_grid.hpp"
#include "../linework/linework_model.hpp"
#include <string>
#include <memory>
#include <optional>

namespace Draw {

// Modos de mesclagem inspirados no Krita, W3C e Paint Tool SAI 2
enum class BlendMode : uint8_t {
    Normal = 0,
    Multiply,
    Screen,
    Overlay,
    Luminosity,   // Brilho / Shine / Adição (Subexposição linear do Photoshop)
    Shade,        // Sombra / Shade do SAI: Queimar linear
    Color,
    BinaryThreshold, // Modo 1-bit para arte-final P&B
    Darken,       // Escurecer
    Lighten,      // Clarear
    ColorDodge,   // Subexposição de Cor
    ColorBurn,    // Superexposição de Cor
    HardLight,    // Luz Direta
    SoftLight,    // Luz Suave
    Difference,   // Diferença
    LinearLight,  // Luz Linear (o "Shade/Shine" do SAI ao exportar PSD)
    Hue,          // Matiz: a matiz da camada com a saturação e a luminosidade do fundo
    Saturation,   // Saturação: a saturação da camada com a matiz e a luminosidade do fundo
    Luminance,    // Luminância (a "Luminosidade" do Krita e do Photoshop): só o brilho da camada
    DarkerColor,  // Cor mais escura: a cor inteira de quem tem menos luminância
    LighterColor, // Cor mais clara
    Exclusion,    // Exclusão
    VividLight,   // Luz brilhante
    PinLight,     // Luz do pino
    HardMix,      // Mistura sólida
    Subtract,     // Subtrair
    Divide,       // Dividir
    Dissolve      // Dissolver: a transparência vira pontos opacos (BlendMath::BlendAt)
    // Modo novo sempre no fim: o valor vai gravado no .draw.
};
inline constexpr BlendMode kLastBlendMode = BlendMode::Dissolve;

// Tipo de Camada
enum class LayerType : uint8_t {
    Raster = 0,
    VectorLinework,
    Folder
};

class Layer {
public:
    Layer(std::string name = "Camada 1", LayerType type = LayerType::Raster)
        : name_(std::move(name)), type_(type) {
        if (type_ == LayerType::VectorLinework) {
            linework_.emplace();
        }
    }

    ~Layer() = default;

    // Propriedades Básicas
    [[nodiscard]] const std::string& Name() const noexcept { return name_; }
    void SetName(std::string name) { name_ = std::move(name); }

    [[nodiscard]] LayerType Type() const noexcept { return type_; }
    // Grid de camada Linework é derivado do modelo vetorial: ferramentas raster não escrevem nela.
    [[nodiscard]] bool IsLinework() const noexcept { return type_ == LayerType::VectorLinework; }

    // Uso exclusivo do desserializador .draw (F8d): um layer_type=1 legado (F8c, sem apêndice)
    // continua Raster; só quando o apêndice declara os traços daquele id a camada é promovida.
    void PromoteToLinework() {
        // Só um Raster legado pode ser promovido; Folder e Linework ficam intactos.
        if (type_ != LayerType::Raster) {
            return;
        }
        type_ = LayerType::VectorLinework;
        if (!linework_) {
            linework_.emplace();
        }
        BumpRevision();
    }

    [[nodiscard]] uint32_t Revision() const noexcept { return revision_; }
    void BumpRevision() noexcept { revision_++; }

    [[nodiscard]] float Opacity() const noexcept { return opacity_; }
    void SetOpacity(float op) noexcept { 
        opacity_ = (op < 0.0f) ? 0.0f : (op > 1.0f ? 1.0f : op); 
        BumpRevision();
    }

    [[nodiscard]] BlendMode Mode() const noexcept { return blend_mode_; }
    void SetBlendMode(BlendMode mode) noexcept { 
        blend_mode_ = mode; 
        BumpRevision();
    }

    // Pasta isolada: o conteúdo é composto sozinho e só então misturado, com o modo e a opacidade da
    // pasta. Sem isto a pasta só organiza ("passar através") e o modo dela não vale.
    [[nodiscard]] bool IsolatesContent() const noexcept { return isolated_ && type_ == LayerType::Folder; }
    void SetIsolated(bool isolated) noexcept {
        isolated_ = isolated;
        BumpRevision();
    }
    // Pasta que entra na pilha como uma imagem só: isolada ou com contorno.
    [[nodiscard]] bool ComposesApart() const noexcept {
        return type_ == LayerType::Folder && (isolated_ || border_.Enabled());
    }

    [[nodiscard]] bool IsVisible() const noexcept { return visible_; }
    void SetVisible(bool vis) noexcept { 
        visible_ = vis; 
        BumpRevision();
    }

    [[nodiscard]] bool IsLocked() const noexcept { return is_locked_; }
    void SetLocked(bool lock) noexcept { is_locked_ = lock; }

    [[nodiscard]] bool IsClippingGroup() const noexcept { return clipping_group_; }
    void SetClippingGroup(bool clip) noexcept { 
        clipping_group_ = clip; 
        BumpRevision();
    }

    [[nodiscard]] bool IsLockTransparency() const noexcept { return lock_transparency_; }
    void SetLockTransparency(bool lock) noexcept { lock_transparency_ = lock; }

    // F23c: camada de referência — o balde pode detectar a região olhando só as camadas marcadas.
    [[nodiscard]] bool IsReference() const noexcept { return is_reference_; }
    void SetReference(bool reference) noexcept { is_reference_ = reference; }

    [[nodiscard]] int Id() const noexcept { return id_; }
    void SetId(int id) noexcept { id_ = id; }

    [[nodiscard]] int ParentFolderId() const noexcept { return parent_folder_id_; }
    void SetParentFolderId(int id) noexcept { parent_folder_id_ = id; }

    [[nodiscard]] bool IsCollapsed() const noexcept { return is_collapsed_; }
    void SetCollapsed(bool c) noexcept { is_collapsed_ = c; }

    [[nodiscard]] uint32_t ColorTag() const noexcept { return color_tag_; }
    void SetColorTag(uint32_t tag) noexcept { color_tag_ = tag; }

    // Efeito "Alterar Cor da Camada" (Clip Studio Paint Layer Color)
    [[nodiscard]] bool HasLayerColor() const noexcept { return has_layer_color_; }
    void SetLayerColorEnabled(bool enable) noexcept { 
        has_layer_color_ = enable; 
        BumpRevision();
    }
    [[nodiscard]] Color32 LayerColor() const noexcept { return layer_color_; }
    void SetLayerColor(Color32 c) noexcept { 
        layer_color_ = c; 
        BumpRevision();
    }
    [[nodiscard]] Color32 SubColor() const noexcept { return sub_color_; }
    void SetSubColor(Color32 c) noexcept { 
        sub_color_ = c; 
        BumpRevision();
    }

    // Efeito de contorno de grupo: envolve a silhueta combinada de tudo que está dentro da pasta
    // (lido pelo compositor; não altera pixels). Vivo, como o efeito de cor da camada.
    [[nodiscard]] bool HasBorder() const noexcept { return border_.Enabled(); }
    [[nodiscard]] const BorderEffect& Border() const noexcept { return border_; }
    [[nodiscard]] BorderEffect& Border() noexcept { return border_; }
    void SetBorder(const BorderEffect& border) noexcept {
        border_ = border;
        BumpRevision();
    }
    void ClearBorder() noexcept {
        border_ = BorderEffect{};
        BumpRevision();
    }

    // Grid de pixels da camada
    [[nodiscard]] SparseGrid& Grid() noexcept { return grid_; }
    [[nodiscard]] const SparseGrid& Grid() const noexcept { return grid_; }

    // Modelo vetorial: existe só em LayerType::VectorLinework (nullptr nos demais).
    // Grid() dessa camada é a rasterização do modelo (ver linework_rasterizer.hpp).
    [[nodiscard]] LineworkModel* Linework() noexcept { return linework_ ? &*linework_ : nullptr; }
    [[nodiscard]] const LineworkModel* Linework() const noexcept { return linework_ ? &*linework_ : nullptr; }

    // Máscara opcional da camada (canal alfa 8-bit por tile)
    // Máscara de camada (F25): o alfa de cada pixel da grade diz QUANTO ESCONDE do pixel da camada
    // (0 = nada, 255 = tudo). Sem ladrilho = tudo à mostra, então a grade segue as regras de
    // qualquer grade esparsa (podar vazios, transladar, recortar).
    [[nodiscard]] bool HasMask() const noexcept { return has_mask_; }
    void EnableMask(bool enable = true) noexcept { has_mask_ = enable; }
    // Máscara desativada: continua na camada, mas não esconde nada até ser reativada.
    [[nodiscard]] bool IsMaskActive() const noexcept { return mask_active_; }
    void SetMaskActive(bool active) noexcept { mask_active_ = active; }
    // A máscara muda o que se vê? É esta a pergunta de quem compõe, lê cor ou mescla.
    [[nodiscard]] bool MaskHides() const noexcept { return has_mask_ && mask_active_; }
    // O que as ferramentas de pincel pintam nesta camada: os pixels ou a máscara. É escolha de
    // quem edita (painel de camadas), não entra no arquivo nem no desfazer. Só vale com máscara.
    [[nodiscard]] bool PaintsOnMask() const noexcept { return has_mask_ && mask_is_paint_target_; }
    // Há onde pintar: pasta não tem pixels e os do Linework saem dos traços; nas duas, só a máscara
    // (quando é o alvo).
    [[nodiscard]] bool TakesPaint() const noexcept { return type_ == LayerType::Raster || PaintsOnMask(); }
    void SetMaskPaintTarget(bool on) noexcept { mask_is_paint_target_ = on; }
    [[nodiscard]] SparseGrid& MaskGrid() noexcept { return mask_grid_; }
    [[nodiscard]] const SparseGrid& MaskGrid() const noexcept { return mask_grid_; }

    // F21h: plano de umidade (tinta molhada entre traços; célula em wet_paint.hpp). Vazio = seco.
    [[nodiscard]] SparseGrid& WetGrid() noexcept { return wet_grid_; }
    [[nodiscard]] const SparseGrid& WetGrid() const noexcept { return wet_grid_; }

    // Cópia independente: metadados, modelo vetorial e todos os pixels.
    [[nodiscard]] std::shared_ptr<Layer> Clone() const { return CloneImpl(false); }
    // Como Clone, mas os ladrilhos são DIVIDIDOS com esta camada (SparseGrid::ShareTiles), sem copiar
    // pixel: snapshot para leitura (autosave). Quem escrever depois num ladrilho o copia antes.
    [[nodiscard]] std::shared_ptr<Layer> CloneSharingTiles() const { return CloneImpl(true); }

private:
    [[nodiscard]] std::shared_ptr<Layer> CloneImpl(bool share_tiles) const {
        auto clone = std::make_shared<Layer>(name_, type_);
        clone->opacity_ = opacity_;
        clone->blend_mode_ = blend_mode_;
        clone->isolated_ = isolated_;
        clone->visible_ = visible_;
        clone->is_locked_ = is_locked_;
        clone->clipping_group_ = clipping_group_;
        clone->lock_transparency_ = lock_transparency_;
        clone->is_reference_ = is_reference_;
        clone->has_mask_ = has_mask_;
        clone->mask_active_ = mask_active_;
        clone->id_ = id_;
        clone->parent_folder_id_ = parent_folder_id_;
        clone->is_collapsed_ = is_collapsed_;
        clone->color_tag_ = color_tag_;
        clone->has_layer_color_ = has_layer_color_;
        clone->layer_color_ = layer_color_;
        clone->sub_color_ = sub_color_;
        clone->border_ = border_;
        clone->linework_ = linework_;

        if (share_tiles) {
            clone->grid_ = grid_.ShareTiles();
            if (has_mask_) {
                clone->mask_grid_ = mask_grid_.ShareTiles();
            }
            clone->wet_grid_ = wet_grid_.ShareTiles();
            return clone;
        }

        grid_.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& t) {
            Tile* ct = clone->grid_.GetOrCreateTile(tx, ty);
            if (ct) {
                *ct = t;
            }
        });
        if (has_mask_) {
            mask_grid_.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& t) {
                Tile* ct = clone->mask_grid_.GetOrCreateTile(tx, ty);
                if (ct) {
                    *ct = t;
                }
            });
        }
        wet_grid_.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& t) {
            Tile* ct = clone->wet_grid_.GetOrCreateTile(tx, ty);
            if (ct) {
                *ct = t;
            }
        });
        return clone;
    }

    std::string name_;
    LayerType type_ = LayerType::Raster;
    float opacity_ = 1.0f;
    BlendMode blend_mode_ = BlendMode::Normal;
    bool isolated_ = false;
    bool visible_ = true;
    bool is_locked_ = false;
    bool clipping_group_ = false;
    bool lock_transparency_ = false;
    bool is_reference_ = false;
    bool has_mask_ = false;
    bool mask_active_ = true;
    bool mask_is_paint_target_ = false;

    int id_ = 0;
    int parent_folder_id_ = 0;
    bool is_collapsed_ = false;
    uint32_t revision_ = 0;

    uint32_t color_tag_ = 0;
    BorderEffect border_;

    SparseGrid grid_;
    SparseGrid mask_grid_;
    SparseGrid wet_grid_;
    std::optional<LineworkModel> linework_;

    bool has_layer_color_ = false;
    Color32 layer_color_ = Color32(43, 130, 232, 255); // Azul padrão CSP #2B82E8
    Color32 sub_color_ = Color32(255, 255, 255, 255);  // Branco padrão CSP #FFFFFF
};

using LayerPtr = std::shared_ptr<Layer>;

// Mapeia a luminância de um pixel para as duas cores do efeito (Clip Studio Paint style)
inline Color32 ApplyLayerColor(Color32 src, Color32 layer_color, Color32 sub_color) noexcept {
    uint32_t y = (299u * src.r + 587u * src.g + 114u * src.b) / 1000u;
    uint32_t inv_y = 255u - y;
    return Color32(
        static_cast<uint8_t>((layer_color.r * inv_y + sub_color.r * y + 127) / 255),
        static_cast<uint8_t>((layer_color.g * inv_y + sub_color.g * y + 127) / 255),
        static_cast<uint8_t>((layer_color.b * inv_y + sub_color.b * y + 127) / 255),
        src.a
    );
}

} // namespace Draw
