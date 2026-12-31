#include "interface_spec.hpp"

#include "../common/ui_text.hpp"
#include <algorithm>

namespace Draw::Zones {

namespace {

constexpr const char* kSpacerId = "esp";

struct ZoneText {
    const char* name;
    int default_size;
};
constexpr std::array<ZoneText, kZoneCount> kZoneTexts{{
    {QT_TRANSLATE_NOOP("Draw::UiText", "Topo 1"), 48},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Topo 2"), 44},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Topo 3"), 36},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Esquerda 1"), 78},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Esquerda 2"), 280},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Direita 2"), 78},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Direita 1"), 320},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Base"), 30},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Flutuante"), 46},
}};

struct ModeText {
    const char* name;
    const char* hint;
};
constexpr std::array<ModeText, kModeCount> kModeTexts{{
    {QT_TRANSLATE_NOOP("Draw::UiText", "Fixa"),
     QT_TRANSLATE_NOOP("Draw::UiText", "Sempre à vista. O desenho fica com o que sobra.")},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Some"),
     QT_TRANSLATE_NOOP("Draw::UiText", "Gaveta: recolhe sozinha e volta quando a caneta chega no lado.")},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Borda"),
     QT_TRANSLATE_NOOP("Draw::UiText", "Fica só uma marquinha. Abre ao chegar perto ou tocar.")},
    {QT_TRANSLATE_NOOP("Draw::UiText", "Flutua"),
     QT_TRANSLATE_NOOP("Draw::UiText", "Sempre à vista, por cima do desenho.")},
}};

ZoneSpec Zone(ZoneMode mode, int size, const QStringList& pieces, bool center_only = false) {
    ZoneSpec zone;
    zone.on = true;
    zone.mode = mode;
    zone.size = size;
    zone.center_only = center_only;
    zone.pieces = pieces;
    return zone;
}

InterfaceSpec Blank(const char* key, const char* name, const QString& theme) {
    InterfaceSpec spec;
    spec.factory_key = QString::fromLatin1(key);
    spec.name = QString::fromUtf8(name);
    spec.theme.preset = theme;
    for (size_t i = 0; i < kZoneTexts.size(); ++i) {
        spec.zones[i].size = kZoneTexts[i].default_size;
    }
    spec.At(ZoneId::Float).mode = ZoneMode::Floating;
    return spec;
}

InterfaceSpec Classic() {
    InterfaceSpec s = Blank("classico", "Clássico", QStringLiteral("grafite"));
    s.tool_names = false;
    s.At(ZoneId::Top1) = Zone(ZoneMode::Fixed, 30, {"menu"});
    s.At(ZoneId::Top2) = Zone(ZoneMode::Fixed, 40, {"rapida"}, true);
    s.At(ZoneId::Top3) = Zone(ZoneMode::Fixed, 32, {"abas", "novo"}, true);
    s.At(ZoneId::Left1) = Zone(ZoneMode::Fixed, kMinColumnPx, {"tools"});
    s.At(ZoneId::Left2) = Zone(ZoneMode::Fixed, 262, {"pinceis", "estab", "basico", "mais", "rasc"});
    s.At(ZoneId::Right1) = Zone(ZoneMode::Fixed, 308, {"cor", "camadas"});
    s.At(ZoneId::Bottom) = Zone(ZoneMode::Fixed, 28, {"status"});
    // Proporção entre os vizinhos: a lista de pincéis e o Básico são os que mais se usam.
    s.panel_heights = {{"pinceis", 230}, {"estab", 80}, {"basico", 190}, {"mais", 110}, {"rasc", 110}};
    return s;
}

InterfaceSpec Studio() {
    InterfaceSpec s = Blank("estudio", "Estúdio", QStringLiteral("escuro"));
    s.At(ZoneId::Top1) = Zone(ZoneMode::Fixed, 52,
        {"menub", "abas", "novo", "pinc", "atual", "tam", "opa", "suav", "ferr", "tema", "interface", "desf", "imers"});
    s.At(ZoneId::Left1) = Zone(ZoneMode::Fixed, 78, {"tools"});
    s.At(ZoneId::Left2) = Zone(ZoneMode::Drawer, 300, {"pinceis", "basico", "mais", "rasc"});
    s.At(ZoneId::Right1) = Zone(ZoneMode::Drawer, 330, {"cor", "camadas", "hist"});
    s.At(ZoneId::Bottom) = Zone(ZoneMode::Fixed, 28, {"status"});
    s.At(ZoneId::Float) = Zone(ZoneMode::Floating, 44, {"vista"});
    return s;
}

InterfaceSpec Essential() {
    InterfaceSpec s = Blank("essencial", "Essencial", QStringLiteral("escuro"));
    s.At(ZoneId::Top1) = Zone(ZoneMode::Fixed, 44,
        {"menu", "esp1", "abas", "novo", "esp2", "tema", "interface", "desf", "imers"});
    s.At(ZoneId::Top2) = Zone(ZoneMode::Fixed, 52,
        {"atual", "tam", "opa", "suav", "ferr", "esp3", "press", "simet", "guia"});
    s.At(ZoneId::Left1) = Zone(ZoneMode::Fixed, 82, {"tools"});
    // O pincel e tudo dele do mesmo lado: em cima para trocar, na gaveta para ajustar a fundo.
    s.At(ZoneId::Left2) = Zone(ZoneMode::Drawer, 300, {"pinceis", "basico", "mais"});
    s.At(ZoneId::Right2) = Zone(ZoneMode::Fixed, 80, {"hist", "rasc", "naveg"});
    s.At(ZoneId::Right1) = Zone(ZoneMode::Fixed, 320, {"cor", "camadas"});
    s.At(ZoneId::Float) = Zone(ZoneMode::Floating, 44, {"vista"});
    return s;
}

InterfaceSpec Immersive() {
    InterfaceSpec s = Blank("imersivo", "Imersivo", QStringLiteral("escuro"));
    s.At(ZoneId::Top1) = Zone(ZoneMode::Edge, 50,
        {"menub", "abas", "novo", "esp1", "pinceis", "tam", "opa", "suav", "ferr", "cor", "esp2", "desf", "tema", "interface"});
    s.At(ZoneId::Left1) = Zone(ZoneMode::Edge, 82, {"tools"});
    s.At(ZoneId::Right1) = Zone(ZoneMode::Edge, 300, {"camadas"});
    s.At(ZoneId::Float) = Zone(ZoneMode::Edge, 44, {"vista"});
    return s;
}

} // namespace

ZoneMode ZoneSpec::ModeInUse() const {
    if (pinned && mode == ZoneMode::Drawer) {
        return ZoneMode::Fixed;
    }
    return pinned && mode == ZoneMode::Edge ? ZoneMode::Floating : mode;
}

bool IsHorizontal(ZoneId id) {
    return id == ZoneId::Top1 || id == ZoneId::Top2 || id == ZoneId::Top3 || id == ZoneId::Bottom ||
           id == ZoneId::Float;
}

bool IsLeftSide(ZoneId id) {
    return id == ZoneId::Left1 || id == ZoneId::Left2;
}

QString ZoneName(ZoneId id) {
    return UiText::tr(kZoneTexts[static_cast<size_t>(id)].name);
}

QString ModeName(ZoneMode mode) {
    return UiText::tr(kModeTexts[static_cast<size_t>(mode)].name);
}

QString ModeHint(ZoneMode mode) {
    return UiText::tr(kModeTexts[static_cast<size_t>(mode)].hint);
}

const std::vector<PieceInfo>& PieceCatalog() {
    static const std::vector<PieceInfo> catalog{
        {"menu", QT_TRANSLATE_NOOP("Draw::UiText", "Menu por nomes"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Os menus do DRAW, um ao lado do outro."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"menub", QT_TRANSLATE_NOOP("Draw::UiText", "Menu num botão"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Os mesmos menus dentro de um botão só."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"abas", QT_TRANSLATE_NOOP("Draw::UiText", "Desenhos abertos"),
         QT_TRANSLATE_NOOP("Draw::UiText", "As abas dos desenhos."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"novo", QT_TRANSLATE_NOOP("Draw::UiText", "Novo desenho"),
         QT_TRANSLATE_NOOP("Draw::UiText", "O + que abre um desenho novo, ao lado das abas."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"rapida", QT_TRANSLATE_NOOP("Draw::UiText", "Barra rápida"),
         QT_TRANSLATE_NOOP("Draw::UiText", "A barra de hoje inteira: arquivo, zoom, giro e layout."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"interface", QT_TRANSLATE_NOOP("Draw::UiText", "Trocar de interface"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Passa para outra interface."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"tema", QT_TRANSLATE_NOOP("Draw::UiText", "Tema claro ou escuro"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Troca de um para o outro e lembra o seu de cada lado."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"desf", QT_TRANSLATE_NOOP("Draw::UiText", "Desfazer e refazer"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Os dois botões."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"imers", QT_TRANSLATE_NOOP("Draw::UiText", "Modo imersivo"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Recolhe tudo para as bordas. O mesmo que Tab."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"status", QT_TRANSLATE_NOOP("Draw::UiText", "Barra de informações"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Tamanho, memória, posição e zoom."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Programa"), PieceShape::Strip},
        {"tools", QT_TRANSLATE_NOOP("Draw::UiText", "Ferramentas"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Numa zona larga, viram várias colunas."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Tools},
        {"vista", QT_TRANSLATE_NOOP("Draw::UiText", "Zoom e giro"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Zoom, giro, espelho, preto e branco, réguas e guias."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"tam", QT_TRANSLATE_NOOP("Draw::UiText", "Tamanho"),
         QT_TRANSLATE_NOOP("Draw::UiText", "O tamanho do pincel."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"opa", QT_TRANSLATE_NOOP("Draw::UiText", "Densidade"),
         QT_TRANSLATE_NOOP("Draw::UiText", "A densidade do pincel."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"suav", QT_TRANSLATE_NOOP("Draw::UiText", "Nível do estabilizador"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Só o nível, numa lista."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"press", QT_TRANSLATE_NOOP("Draw::UiText", "Pressão da caneta"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Liga e desliga a força da caneta no traço."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"simet", QT_TRANSLATE_NOOP("Draw::UiText", "Simetria"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Repete o traço do outro lado."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"guia", QT_TRANSLATE_NOOP("Draw::UiText", "Guia do traço"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Prende o traço à régua ou à perspectiva."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"ferr", QT_TRANSLATE_NOOP("Draw::UiText", "Opções da ferramenta"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Muda com a ferramenta: seleção, balde, formas... Some quando se pinta."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"atual", QT_TRANSLATE_NOOP("Draw::UiText", "Pincel em uso"),
         QT_TRANSLATE_NOOP("Draw::UiText", "O traço do pincel; o clique abre a lista para trocar."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {"pinc", QT_TRANSLATE_NOOP("Draw::UiText", "Pincéis favoritos"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Um atalho para cada favorito, os que couberem."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Strip},
        {kSpacerId, QT_TRANSLATE_NOOP("Draw::UiText", "Espaço que estica"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Empurra as peças para os cantos."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Desenho"), PieceShape::Spacer},
        {"pinceis", QT_TRANSLATE_NOOP("Draw::UiText", "Pincéis"),
         QT_TRANSLATE_NOOP("Draw::UiText", "A lista de pincéis e as opções da ferramenta."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"estab", QT_TRANSLATE_NOOP("Draw::UiText", "Estabilizador"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Estabilizador e tamanhos rápidos."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"basico", QT_TRANSLATE_NOOP("Draw::UiText", "Básico"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Tamanho, densidade e dureza."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"mais", QT_TRANSLATE_NOOP("Draw::UiText", "Mais ajustes"),
         QT_TRANSLATE_NOOP("Draw::UiText", "O resto dos ajustes do pincel."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"cor", QT_TRANSLATE_NOOP("Draw::UiText", "Cor"),
         QT_TRANSLATE_NOOP("Draw::UiText", "A roda, os deslizantes e as cores recentes."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"camadas", QT_TRANSLATE_NOOP("Draw::UiText", "Camadas"),
         QT_TRANSLATE_NOOP("Draw::UiText", "O painel de camadas."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"hist", QT_TRANSLATE_NOOP("Draw::UiText", "Histórico"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Os passos do desenho."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"rasc", QT_TRANSLATE_NOOP("Draw::UiText", "Rascunho"),
         QT_TRANSLATE_NOOP("Draw::UiText", "Um cantinho para experimentar a cor."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"naveg", QT_TRANSLATE_NOOP("Draw::UiText", "Navegador"),
         QT_TRANSLATE_NOOP("Draw::UiText", "A miniatura do desenho."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
        {"recentes", QT_TRANSLATE_NOOP("Draw::UiText", "Cores recentes"),
         QT_TRANSLATE_NOOP("Draw::UiText", "As últimas cores e as paletas."),
         QT_TRANSLATE_NOOP("Draw::UiText", "Painéis"), PieceShape::Panel},
    };
    return catalog;
}

bool IsSpacer(const QString& id) {
    return id.startsWith(QLatin1String(kSpacerId));
}

bool IsPanel(const QString& id) {
    const PieceInfo* info = FindPiece(id);
    return info && info->shape == PieceShape::Panel;
}

const PieceInfo* FindPiece(const QString& id) {
    const QString key = IsSpacer(id) ? QString::fromLatin1(kSpacerId) : id;
    for (const PieceInfo& piece : PieceCatalog()) {
        if (key == QLatin1String(piece.id)) {
            return &piece;
        }
    }
    return nullptr;
}

QString FreshPieceId(const InterfaceSpec& spec, const QString& id) {
    if (!IsSpacer(id)) {
        return id;
    }
    int number = 1;
    while (spec.IndexOfZoneWith(QString::fromLatin1(kSpacerId) + QString::number(number)) >= 0) {
        ++number;
    }
    return QString::fromLatin1(kSpacerId) + QString::number(number);
}

const std::vector<InterfaceSpec>& FactoryInterfaces() {
    static const std::vector<InterfaceSpec> all{Classic(), Studio(), Essential(), Immersive()};
    return all;
}

const InterfaceSpec* FindFactory(const QString& key) {
    const std::vector<InterfaceSpec>& all = FactoryInterfaces();
    const auto found = std::find_if(all.begin(), all.end(), [&key](const InterfaceSpec& spec) {
        return spec.factory_key == key;
    });
    return found == all.end() ? nullptr : &*found;
}

} // namespace Draw::Zones
