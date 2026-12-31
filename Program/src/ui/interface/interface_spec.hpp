#pragma once

// O que uma interface É: zonas com peças, o comportamento de cada zona e o tema. Sem widget nenhum
// aqui: Clássico, Estúdio, Essencial e Imersivo são só valores diferentes desta estrutura.

#include <QByteArray>
#include <QMap>
#include <QRect>
#include <QSet>
#include <QString>
#include <QStringList>
#include <array>
#include <vector>

namespace Draw::Zones {

enum class ZoneId { Top1, Top2, Top3, Left1, Left2, Right2, Right1, Bottom, Float };
inline constexpr int kZoneCount = 9;
inline constexpr std::array<ZoneId, kZoneCount> kAllZones{
    ZoneId::Top1, ZoneId::Top2, ZoneId::Top3, ZoneId::Left1, ZoneId::Left2,
    ZoneId::Right2, ZoneId::Right1, ZoneId::Bottom, ZoneId::Float};

enum class ZoneMode {
    Fixed,     // sempre à vista, o desenho fica com o que sobra
    Drawer,    // gaveta da altura toda: recolhe e volta quando a caneta chega no lado
    Edge,      // só uma marquinha na borda
    Floating   // sempre à vista, por cima do desenho
};
inline constexpr int kModeCount = 4;

inline constexpr int kMinBarPx = 26;
inline constexpr int kMaxBarPx = 90;
inline constexpr int kMinColumnPx = 46;
inline constexpr int kMaxColumnPx = 460;
inline constexpr int kMinLooseColumnHeightPx = 200;
// Coluna mais estreita que isto mostra os painéis como botões que abrem ao lado.
inline constexpr int kNarrowColumnPx = 150;
inline constexpr int kMinEdgePx = 8;
inline constexpr int kMaxEdgePx = 80;
inline constexpr int kDefaultEdgePx = 24;

struct ZoneSpec {
    bool on = false;
    ZoneMode mode = ZoneMode::Fixed;
    int size = 0;
    int height = 0;             // coluna de painéis solta sobre o desenho; 0 = toda a altura que há
    bool pinned = false;                // o alfinete: gaveta fica encostada, borda fica à vista
    bool pinned_in_immersive = false;   // o mesmo enquanto o Tab recolhe tudo
    bool center_only = false;   // topos e base: só entre as colunas, sem cobrir a janela toda
    QStringList pieces;

    // O comportamento que vale agora, já contando o alfinete.
    [[nodiscard]] ZoneMode ModeInUse() const;

    bool operator==(const ZoneSpec&) const = default;
};

struct ThemeChoice {
    QString preset = QStringLiteral("grafite");
    QString accent;             // "#RRGGBB"; vazio = o do tema
    QString background;         // "#RRGGBB" de onde saem os fundos; vazio = o do tema
    int radius_percent = 100;
    int font_percent = 100;
    QByteArray custom;          // .theme completo, quando alguém mexe em "Todas as cores"

    bool operator==(const ThemeChoice&) const = default;
};

// Painéis soltos numa janelinha: por cima do desenho ou numa janela do sistema (outro monitor).
struct FloatingGroup {
    QStringList pieces;
    QRect rect;                 // dentro da janela do DRAW; na própria, a posição na tela
    bool own_window = false;

    bool operator==(const FloatingGroup&) const = default;
};

struct InterfaceSpec {
    QString name;
    QString based_on;
    QString factory_key;   // "classico", "estudio"...; vazio nas do usuário
    std::array<ZoneSpec, kZoneCount> zones;
    std::vector<FloatingGroup> floating;
    QSet<QString> tabbed;              // cada um divide a caixa, em abas, com o painel anterior da lista
    QMap<QString, int> panel_heights;  // px; valem como proporção entre os vizinhos
    // Altura exigida, e não só proporção: o usuário puxou além do que cabia e a coluna passou a rolar.
    QSet<QString> firm_heights;
    QStringList color_tabs;            // ordem das abas de dentro da Cor; vazia = a de sempre
    QMap<QString, ZoneId> homes;       // de que zona saiu o painel solto ou fechado
    bool tool_names = true;
    bool hide_while_painting = false;
    int edge_px = kDefaultEdgePx;
    ThemeChoice theme;

    [[nodiscard]] bool IsFactory() const { return !factory_key.isEmpty(); }
    [[nodiscard]] ZoneSpec& At(ZoneId id) { return zones[static_cast<size_t>(id)]; }
    [[nodiscard]] const ZoneSpec& At(ZoneId id) const { return zones[static_cast<size_t>(id)]; }
    // A zona LIGADA ou não que guarda a peça; -1 se ela está fora da interface.
    [[nodiscard]] int IndexOfZoneWith(const QString& piece) const;
    [[nodiscard]] int IndexOfFloatingWith(const QString& piece) const;
    // À vista: numa zona ligada ou solta.
    [[nodiscard]] bool Shows(const QString& piece) const;
    void Remove(const QString& piece);
    // Põe (ou muda) a peça na posição; at < 0 = no fim. Liga a zona.
    void Place(const QString& piece, ZoneId zone, int at = -1);
    // Várias de uma vez, na ordem, mantendo as abas entre elas.
    void PlaceAll(const QStringList& pieces, ZoneId zone, int at);
    // No fim das abas da caixa de `onto`; com `beside`, logo antes ou depois daquela aba.
    void PlaceInTab(const QString& piece, const QString& onto);
    void PlaceBesideTab(const QString& piece, const QString& beside, bool after);
    // De volta para dentro da Cor (ou só trocando a ordem das abas de lá).
    void PlaceInColor(const QString& piece, const QString& beside, bool after);
    void PlaceInFloating(const QString& piece, const QString& neighbour, bool after);
    // Solta as peças juntas; de onde saíram fica anotado para a volta.
    void Float(const QStringList& pieces, const QRect& rect, bool own_window);
    // De volta à zona de origem. Quem não tem origem (aba da Cor, painel do menu) só sai.
    void ReturnHome(const QStringList& pieces);
    // Mesma montagem e mesmo tema, sem olhar o nome.
    [[nodiscard]] bool SameDesign(const InterfaceSpec& other) const;
    // Só a montagem, sem nome nem tema.
    [[nodiscard]] bool SameLayout(const InterfaceSpec& other) const;
    void CopyLayoutFrom(const InterfaceSpec& other);

    bool operator==(const InterfaceSpec&) const = default;

private:
    [[nodiscard]] QStringList* ListWith(const QString& piece);
    void InsertInto(QStringList& list, const QString& piece, int at) const;
    void KeepHome(const QString& piece, int from);
};

// As abas de dentro da Cor, na ordem de sempre. "cor" é a da Roda, que não sai de lá.
[[nodiscard]] const QStringList& ColorTabPieces();
[[nodiscard]] bool IsHorizontal(ZoneId id);
[[nodiscard]] bool IsLeftSide(ZoneId id);
[[nodiscard]] QString ZoneName(ZoneId id);
[[nodiscard]] QString ModeName(ZoneMode mode);
[[nodiscard]] QString ModeHint(ZoneMode mode);

enum class PieceShape {
    Strip,     // peça de barra, com altura de barra
    Panel,     // painel: numa barra ou coluna estreita vira botão
    Tools,     // grade de ferramentas
    Spacer
};

// Os textos saem marcados para tradução: mostre com UiText::tr.
struct PieceInfo {
    const char* id;
    const char* name;
    const char* hint;
    const char* group;
    PieceShape shape;
};

[[nodiscard]] const std::vector<PieceInfo>& PieceCatalog();
// Espaços se repetem ("esp1", "esp2"): todos respondem pela entrada "esp".
[[nodiscard]] const PieceInfo* FindPiece(const QString& id);
[[nodiscard]] bool IsSpacer(const QString& id);
[[nodiscard]] bool IsPanel(const QString& id);
// "esp" vira o próximo número livre; o resto volta como veio.
[[nodiscard]] QString FreshPieceId(const InterfaceSpec& spec, const QString& id);

[[nodiscard]] const std::vector<InterfaceSpec>& FactoryInterfaces();
[[nodiscard]] const InterfaceSpec* FindFactory(const QString& key);

} // namespace Draw::Zones
