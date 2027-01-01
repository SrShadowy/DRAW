#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QJsonObject>
#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <functional>

class QPainter;

namespace Draw {

// Uma referência: imagem ou nota, no quadro ou solta na mesa em volta do desenho. Nada daqui mexe nos
// pixels da imagem original: recorte, espelho e P&B são só o jeito de mostrar.
//
// "uv" é um ponto dela em fração (0 a 1) do que está à vista, já com recorte e espelho.
struct ReferenceItem {
    static constexpr double kMaxInnerZoom = 10;

    QImage image;               // nula numa nota
    QString name;               // do arquivo, ou dado pela pessoa; vazio = sem nome
    QPointF center;             // centro no quadro (na mesa: no desenho, ou na tela se fixada)
    double scale = 1;           // tamanho da própria imagem
    double rotation_deg = 0;    // giro da própria imagem

    bool mirrored = false;
    QImage gray;                // a mesma imagem em P&B (1 byte por pixel); nula = em cores
    QRectF crop;                // em pixels da imagem; nulo = inteira
    QString note;
    QSizeF note_size;
    bool grid = false;
    QList<QLineF> lines;        // linhas de construção, em uv

    // Só na mesa.
    QRectF link;                // a parte do desenho a que se refere; nulo = solta
    bool overlay = false;       // também por baixo do que se vê no desenho, transparente
    bool pinned = false;        // parada na tela: não acompanha o zoom do desenho
    double inner_zoom = 1;      // zoom por dentro da moldura, fixada
    QPointF inner_at;           // uv do canto de cima do que o zoom mostra

    [[nodiscard]] bool IsNote() const noexcept { return image.isNull(); }
    [[nodiscard]] bool IsLinked() const noexcept { return !link.isEmpty(); }
    [[nodiscard]] const QImage& Shown() const noexcept { return gray.isNull() ? image : gray; }
    [[nodiscard]] QRectF Source() const noexcept { return crop.isEmpty() ? QRectF(image.rect()) : crop; }
    [[nodiscard]] QSizeF Size() const noexcept { return IsNote() ? note_size : Source().size(); }
};

// Onde quem lê o arquivo deixa o nome dele (texto da QImage), para a referência nascer com nome.
inline constexpr char kReferenceNameKey[] = "draw-name";

[[nodiscard]] ReferenceItem MakeReferenceNote(const QString& text, const QPointF& center, double scale);
// Mede a altura de novo; a folha cresce para baixo, com a borda de cima parada.
void SetReferenceNote(ReferenceItem& item, const QString& text);
// Onde o texto fica na folha, a letra e a cor dele, para escrever exatamente por cima.
[[nodiscard]] QRectF ReferenceNoteRoom(const ReferenceItem& item);
[[nodiscard]] QFont ReferenceNoteFont(double scale, double dpi);
[[nodiscard]] QColor ReferenceNoteInk();

// De um ponto no espaço do `center` para uv, e de volta.
[[nodiscard]] QPointF ReferenceUvAt(const ReferenceItem& item, const QPointF& point);
[[nodiscard]] QPointF ReferencePointAt(const ReferenceItem& item, const QPointF& uv);
[[nodiscard]] bool ReferenceCovers(const ReferenceItem& item, const QPointF& point);
// A cor que se vê em uv; inválida numa nota ou fora da imagem.
[[nodiscard]] QColor ReferenceColorAt(const ReferenceItem& item, const QPointF& uv);

void SetReferenceGray(ReferenceItem& item, bool on);
// `part` em uv. O que fica não sai do lugar, e a parte ligada do desenho encolhe junto.
void CropReference(ReferenceItem& item, const QRectF& part);
void UncropReference(ReferenceItem& item);
// O zoom de dentro da moldura, com `uv` parado.
void ZoomInsideReference(ReferenceItem& item, double factor, const QPointF& uv);
// As cores que mais aparecem, bem diferentes entre si.
[[nodiscard]] QList<QColor> ReferencePalette(const ReferenceItem& item, int count);

// No espaço do `center`, com grade e linhas.
void PaintReference(QPainter& painter, const ReferenceItem& item);
// Pinta pelo `paint`; com `tones`, o que ele pintou dentro de `area` sai nos mesmos tons do desenho.
void PaintToned(QPainter& painter, const QRect& area, bool tones, const std::function<void(QPainter&)>& paint);
// Grade e linhas de `item` dentro de `area`.
void PaintReferenceLines(QPainter& painter, const ReferenceItem& item, const QRectF& area);

// Escurece o que um recorte vai tirar; `part` em uv.
void PaintReferenceCrop(QPainter& painter, const ReferenceItem& item, const QRectF& part);

// O que passa do lugar, da escala e do giro; só grava o que foi mudado. `gray` é refeito ao ler.
void WriteReferenceExtras(const ReferenceItem& item, QJsonObject& out);
void ReadReferenceExtras(const QJsonObject& saved, ReferenceItem& item);

} // namespace Draw
