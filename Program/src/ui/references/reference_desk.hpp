#pragma once

#include "../../core/base/types.hpp"
#include "../dialogs/reference_board_store.hpp"
#include "../dialogs/reference_item_bar.hpp"
#include "../dialogs/reference_undo.hpp"
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class QKeyEvent;
class QPainter;
class QTransform;

namespace Draw {

class Canvas;
class CanvasWidget;
class ReferenceCard;
class ReferenceLinkHandle;
class ReferenceNoteEditor;

// Quem tem o teclado nas referências (a vista do quadro e os cartões da mesa) leva esta propriedade: é
// por ela que o KeymapManager deixa passar desfazer, colar e apagar.
inline constexpr char kReferenceKeysProperty[] = "referenceKeys";
[[nodiscard]] bool OwnsReferenceKey(const QKeyEvent& key);

// As referências soltas em volta do desenho. Andam e crescem com a vista, mas ficam de pé quando ela
// gira, como papéis numa mesa. Cada documento tem as suas; com o documento salvo, elas voltam quando ele
// é aberto de novo. Só apresentação (I7): não tocam pixels, histórico nem o arquivo do desenho.
//
// Coordenadas: as do desenho, ou as da tela (do canvas) nas fixadas. Implementação: reference_desk.cpp
// (documentos e lugares), _input (arrastar), _actions (a barrinha, o menu e a ligação) e _marks (o que
// aparece no desenho e levar a vista até lá).
class ReferenceDesk : public QObject {
    Q_OBJECT

public:
    static constexpr int kSaveDelayMs = 600;

    // `folder` guarda as mesas dos documentos salvos.
    ReferenceDesk(CanvasWidget& canvas, QString folder);
    ~ReferenceDesk() override;

    // O documento à vista. Sem caminho (ainda não salvo), a mesa dele só dura enquanto estiver aberto.
    void Open(const std::shared_ptr<Canvas>& document, const QString& path);

    // O documento vai fechar. Sem arquivo, as soltas dele só existem aqui: voltam para o quadro.
    void Close(const std::shared_ptr<Canvas>& document);
    void CloseAll();

    [[nodiscard]] const ReferenceBoard& Board() const;
    [[nodiscard]] int Selected() const noexcept { return selected_; }
    void Select(int index);
    [[nodiscard]] ReferenceCard* Card(size_t index) const { return cards_.at(index); }
    [[nodiscard]] ReferenceItemBar& Bar() const noexcept { return *bar_; }

    void Put(ReferenceItem item);   // ao lado do desenho, num tamanho bom de ver
    // Vinda do quadro: segue a caneta até soltar. `item` com a escala que tinha na tela.
    void Carry(ReferenceItem item, const QPointF& global);
    void DropCarried(bool keep);
    [[nodiscard]] bool Carrying() const noexcept { return carrying_; }

    void Act(ReferenceAction action);
    void Undo();
    void Redo();
    void SetShown(bool on);
    [[nodiscard]] bool Shown() const noexcept { return shown_; }
    void LookAtAll();            // o desenho inteiro e as soltas em volta
    void AskName();              // o nome que a escolhida mostra no desenho
    void LookAt(size_t index);   // a vista vai até ela, ou até a parte do desenho ligada a ela

    // Devolver ao quadro: nullopt = pelo botão. Devolve se ele aceitou.
    using GiveBack = std::function<bool(const ReferenceItem&, std::optional<QPointF> global)>;
    void SetGiveBack(GiveBack give_back) { give_back_ = std::move(give_back); }
    void SetPickProbe(std::function<bool(Qt::KeyboardModifiers)> probe) { would_pick_ = std::move(probe); }
    void SetDetailShown(bool on);

    // Dos cartões e das alças.
    bool PressCard(size_t index, const QPointF& global, Qt::KeyboardModifiers modifiers);
    void PressLink(const QPointF& global, bool resize);
    void MovePointer(const QPointF& global, Qt::KeyboardModifiers modifiers);
    void ReleasePointer(const QPointF& global);
    void HoverCard(size_t index, const QPointF& global);
    void LeaveCard();
    bool WheelCard(size_t index, const QPointF& global, int steps);
    void ShowMenu(size_t index, const QPoint& global);
    void PressKey(const QKeyEvent& key);

signals:
    void changed();   // quantas são, ou se estão à vista
    void colorPicked(Color32 color);
    void colorPreviewed(Color32 color);
    void detailWanted(bool on);
    // A caneta está neste ponto da referência (ou da parte do desenho ligada a ela).
    void pointed(const Draw::ReferenceItem& item, const QPointF& uv);

private:
    struct Desk {
        ReferenceBoard board;
        ReferenceUndo undo;
        QString path;
        std::optional<ReferenceBoardStore> store;
    };
    enum class Gesture { None, Body, Corner, Turn, Line, Crop, Pick, LinkMove, LinkResize };
    enum class Mode { None, Line, Crop };

    void GiveBackUnsaved(Desk& desk);
    void SaveNow();
    void Changed();
    void EnsureTools();
    void SyncCards();
    void Layout();
    void RefreshBar();
    void StepHistory(bool back);
    void Edit(const std::function<void(ReferenceItem&)>& change);
    void RemoveSelected();
    void ToggleLink(ReferenceItem& item) const;
    void TogglePin(ReferenceItem& item) const;
    void SetMode(Mode mode);
    void WriteNote();
    void SetNoteText(const QString& text);   // enquanto se escreve
    void PickAt(const QPointF& global);
    void PointDrawing(const QPointF& canvas_point);
    void SetDrawingDot(const std::optional<QPointF>& canvas_point, const QColor& color = {});
    void PaintThread(QPainter& painter, size_t index, const QTransform& canvas_to_screen) const;
    void PaintMarks(QPainter& painter, const QTransform& canvas_to_screen) const;
    void FitView(const QRectF& canvas_area, double margin);

    [[nodiscard]] QPointF ToScreen(const QPointF& canvas_point) const;
    [[nodiscard]] QPointF ToCanvas(const QPointF& screen) const;
    [[nodiscard]] QPointF Local(const QPointF& global) const;
    [[nodiscard]] ReferenceItem OnScreen(const ReferenceItem& item) const;
    [[nodiscard]] ReferenceItem FromScreen(ReferenceItem shown) const;
    // A ligada que saiu da vista quando se aproxima do pedaço dela vem para a beirada.
    void BringLinkedToEdge(std::vector<ReferenceItem>& shown) const;

    CanvasWidget& canvas_;
    QString folder_;
    std::map<std::weak_ptr<Canvas>, Desk, std::owner_less<std::weak_ptr<Canvas>>> desks_;
    Desk* desk_ = nullptr;   // a do documento à vista
    std::weak_ptr<Canvas> document_;
    std::vector<ReferenceCard*> cards_;   // filhos do canvas, um por item, na mesma ordem
    ReferenceItemBar* bar_ = nullptr;
    ReferenceLinkHandle* link_move_ = nullptr;
    ReferenceLinkHandle* link_resize_ = nullptr;
    QTimer save_timer_;
    int selected_ = -1;
    QPointer<ReferenceNoteEditor> note_editor_;   // só enquanto se escreve
    bool note_kept_ = false;                       // o desfazer desta escrita já foi guardado
    bool shown_ = true;
    bool detail_shown_ = false;
    bool carrying_ = false;
    std::optional<QPointF> drawing_dot_;   // no desenho
    QColor drawing_dot_color_;

    Mode mode_ = Mode::None;
    Gesture gesture_ = Gesture::None;
    bool moved_ = false;
    QPointF pressed_at_;           // no canvas, em tela
    ReferenceItem start_;          // como estava na tela ao apertar
    QRectF start_link_;
    QPointF anchor_;
    QRectF crop_;
    std::optional<Color32> picked_;
    size_t pick_index_ = 0;
    std::pair<qint64, QRectF> palette_of_;

    GiveBack give_back_;
    std::function<bool(Qt::KeyboardModifiers)> would_pick_;
};

} // namespace Draw
