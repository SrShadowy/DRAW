#pragma once

#include "coop_edit_messages.hpp"
#include "coop_protocol.hpp"
#include "coop_undo_units.hpp"

#include "../core/canvas/canvas.hpp"
#include "coop_linework_messages.hpp"
#include "../core/tiles/tile.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <QObject>
#include <QString>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Draw::Coop {

using TileList = std::vector<std::pair<int32_t, int32_t>>;
using OldTiles = std::unordered_map<uint64_t, TilePtr>;

// Classificacao das notificacoes de rede exibidas no overlay da UI.
enum class NetworkNoticeKind : uint8_t {
    Loading = 0,
    Progress,
    Ok,
    Slow,
    Unstable,
    Disconnected,
    Reconnecting,   // a conexão caiu e a sessão está tentando voltar (F35)
};

// O que a UI enxerga de uma sala, seja ela Host ou Cliente (F14/C1-C2).
class CoopSession : public QObject {
    Q_OBJECT
public:
    explicit CoopSession(QObject* parent = nullptr) : QObject(parent) {}
    ~CoopSession() override = default;

    [[nodiscard]] virtual bool IsHost() const noexcept = 0;
    [[nodiscard]] virtual bool IsActive() const noexcept = 0;
    // Participantes PRONTOS (inclui o proprio usuario).
    [[nodiscard]] virtual std::vector<PeerInfo> Peers() const = 0;
    [[nodiscard]] virtual uint16_t LocalPeerId() const noexcept = 0;
    // Cursor do usuario local; o peer_id e preenchido pela sessao.
    virtual void SendLocalCursor(const CursorMsg& cursor) = 0;
    // Sai da sala (Cliente) ou fecha a sala (Host). Emite ended().
    virtual void Leave() = 0;

    // --- Documento e permissoes (C2, ficha 16 §6b) -------------------------------------
    // Host: o documento oficial. Cliente: a replica (nullptr ate o snapshot chegar).
    [[nodiscard]] virtual std::shared_ptr<Canvas> Document() const = 0;
    [[nodiscard]] virtual RoomMode Mode() const noexcept = 0;
    [[nodiscard]] virtual bool CanEditLayer(int32_t layer_id) const = 0;
    [[nodiscard]] virtual uint16_t OwnerOf(int32_t layer_id) const = 0;

    // --- Traco do usuario local (a UI ja pintou a previa no Document()) ----------------
    // Devolve o client_ref do traco. `first` e o primeiro ponto (BeginStroke). `copies` (F41f):
    // as cópias da simetria, que a UI também já pintou; sem cópias = traço comum.
    virtual uint32_t BeginLocalStroke(int32_t layer_id, const BrushParams& params, Color32 color,
                                      const StrokePoint& first, const StrokeCopies& copies = {}) = 0;
    virtual void AddLocalPoint(uint32_t client_ref, const StrokePoint& point) = 0;
    // Tiles que o traco EM ANDAMENTO ja pintou (BrushEngine::StrokeOldTiles do motor da previa,
    // vivo ate EndLocalStroke). Com isso, um commit atrasado de traco anterior nao apaga a previa
    // sob a caneta. Opcional: o Host pinta direto no oficial e nao precisa.
    virtual void TrackLocalStroke(uint32_t /*client_ref*/, int32_t /*layer_id*/,
                                  const OldTiles* /*live_old_tiles*/) {}
    // `old_tiles`: tiles de ANTES do traco (BrushEngine::StrokeOldTiles), para o Host saber o que
    // difundir e o Cliente poder desfazer a previa se for recusado.
    // `join_previous` = faz parte do mesmo gesto do envio anterior, como em SubmitDelta (F26: a forma
    // automática tira o traço à mão e pinta a forma).
    virtual void EndLocalStroke(uint32_t client_ref, int32_t layer_id, const OldTiles& old_tiles,
                                bool join_previous = false) = 0;
    virtual void RequestAddLayer(const std::string& name, int32_t above_layer_id,
                                 LayerType type = LayerType::Raster) = 0;

    // --- Estrutura de camadas (C3a, ficha 16 §6c) --------------------------------------
    // A UI ja fez a mudanca no Document() (pasta, mover, propriedades...). Verificar ANTES de
    // publicar: nullopt = permitido; senao RevertLocalLayerEdits volta ao estado oficial.
    [[nodiscard]] virtual std::optional<RejectedReason> CheckLocalLayerEdits() const = 0;
    virtual void RevertLocalLayerEdits() = 0;
    // Host: difunde a arvore. Convidado: manda a diferenca ao Host.
    virtual void PublishLocalLayerEdits() = 0;
    // Mexem em pixels: pedido ao Host, que responde com arvore + tiles.
    virtual void RequestMergeDown(int32_t layer_id) = 0;
    virtual void RequestDuplicate(int32_t layer_id) = 0;
    // F52: "Mesclar visíveis" (flatten = false) ou "Achatar imagem" (true); o Host faz e difunde.
    virtual void RequestMergeShown(bool /*flatten*/) {}
    // Linework (C3b): a UI ja mutou o modelo vetorial; calcula o delta e publica.
    virtual void PublishLocalLineworkEdits(int32_t layer_id,
                                            const std::vector<LineworkDelta>& deltas) = 0;

    // --- C4: Ferramentas nao-traco (CAS), Undo cooperativo e papel Espectador --------
    // F39d: `join_previous` = este delta é do mesmo gesto do anterior (mover/Ctrl+T em várias
    // camadas): o Ctrl+Z da sala desfaz o gesto inteiro.
    // F25: `layer_id` pode ser a máscara da camada (MaskPlaneOf), aqui e no traço. `mask`: a edição
    // também a criou, excluiu, ligou ou desligou; aí pode não haver ladrilho nenhum.
    virtual void SubmitDelta(int32_t /*layer_id*/,
                             const std::vector<std::pair<int32_t, int32_t>>& /*tiles*/,
                             const OldTiles& /*old_tiles*/, bool /*join_previous*/ = false,
                             const MaskChange& /*mask*/ = {}) {}
    // Mover camadas inteiras (F14, protocolo 18), já movidas no Document(). `base` guarda cada plano antes de
    // andar; o EditStamp dela é o da hora em que foi tirada. O que voltar em `as_tiles` vai por SubmitDelta.
    [[nodiscard]] virtual uint64_t EditStamp() const { return 0; }
    virtual MoveSent SubmitMove(const MoveBase& /*base*/, PlaneMove /*move*/) { return {}; }
    // Vale para o gesto mais novo, mesmo que o Host ainda não o tenha confirmado: aí o pedido espera
    // por ele. false = não há nada meu para desfazer (refazer).
    virtual bool RequestUndo() { return false; }
    // Já dá para desfazer na hora: há um passo confirmado.
    [[nodiscard]] virtual bool CanUndoInSession() const { return false; }
    virtual bool RequestRedo() { return false; }
    [[nodiscard]] virtual bool CanRedoInSession() const { return false; }
    [[nodiscard]] virtual SessionHistory OwnHistory() const { return {}; }
    // Nome do passo que a UI vai mandar em seguida (EndLocalStroke ou SubmitDelta), para o
    // histórico. Só local.
    void NameNextEdit(std::string name) { next_edit_name_ = std::move(name); }
    [[nodiscard]] virtual bool IsSpectator() const { return false; }
    virtual void SetPeerSpectator(uint16_t /*peer_id*/, bool /*spectator*/) {}

signals:
    void peersChanged();
    void remoteCursor(const Draw::Coop::CursorMsg& cursor);
    void remotePeerLeft(quint16 peer_id);
    // Outro participante caiu e está tentando voltar (`online` = false) ou voltou (F35). Enquanto
    // está fora ele continua na sala: mesmas camadas, mesmo id.
    void remotePeerLink(quint16 peer_id, bool online);
    // F35: a retomada precisou do documento completo, e ele vai ser recarregado no MESMO Canvas.
    // Antes (`documentAboutToReload`) a UI encerra o que estiver em andamento nele; depois
    // (`documentReloaded`) camadas, ladrilhos e ponteiros de antes não valem mais.
    void documentAboutToReload();
    void documentReloaded();
    // Só no convidado, logo antes de `documentReloaded`: a folha mudou de tamanho e o desenho andou isto.
    void sheetShifted(double dx, double dy);
    // Fim definitivo da sessao (saida, queda, recusa). `reason` e legivel para o usuario.
    void ended(const QString& reason);
    // Pixels do Document() mudaram por acao remota: repintar estes tiles desta camada.
    void tilesChanged(int layer_id, const Draw::Coop::TileList& tiles);
    // Pilha de camadas mudou (camada nova). `select_layer_id` >= 0: tornar ativa (fui eu que criei).
    void layersChanged(int select_layer_id);
    void ownersChanged();
    void roomModeChanged(int mode);
    // O Host recusou uma acao minha (a previa ja foi desfeita). Texto legivel.
    void editRejected(const QString& reason);
    // Estado e progresso da rede (carregando, porcentagem, lentidao, queda). `progress_percent` < 0 = sem barra.
    void networkNotice(Draw::Coop::NetworkNoticeKind kind, const QString& text, int progress_percent);
    // Telemetria continua de latencia (ms) para o HUD F9. < 0 = ainda nao medido.
    void networkLatencyUpdated(int rtt_ms, int sync_ms);
    // Modelo vetorial de uma camada Linework mudou (repintar overlay de nos/alcas).
    void lineworkChanged(int layer_id);
    // Previa ao vivo do traco de outro participante (C2b: overlay por peer, nunca toca o Canvas).
    void remoteStrokeBegan(quint16 author, quint32 client_ref, int layer_id, double size_px,
                           quint32 color_rgba, bool is_eraser, const Draw::StrokeCopies& copies);
    void remoteStrokePoints(quint16 author, quint32 client_ref,
                            const std::vector<Draw::StrokePoint>& points);
    void remoteStrokeEnded(quint16 author, quint32 client_ref);
    void remoteStrokeCommitted(quint16 author, quint32 client_ref);

protected:
    static constexpr char kStrokeStepName[] = DRAW_UI_TEXT("Draw::UiText", "Traço");
    static constexpr char kEditStepName[] = DRAW_UI_TEXT("Draw::UiText", "Edição");
    [[nodiscard]] std::string TakeEditName(const char* fallback) {
        std::string name = next_edit_name_.empty() ? std::string(fallback) : std::move(next_edit_name_);
        next_edit_name_.clear();
        return name;
    }

private:
    std::string next_edit_name_;
};

// Cor do participante por id (paleta fixa e distinguivel).
[[nodiscard]] uint32_t PeerColorFor(uint16_t peer_id) noexcept;

// Texto legivel para o usuario.
[[nodiscard]] QString DescribeReject(RejectReason reason);
[[nodiscard]] QString DescribeRejected(RejectedReason reason);
[[nodiscard]] QString DescribeRoomMode(RoomMode mode);
// Formata "<verbo>... XX%" (e tamanho em MB quando >= 1 MiB) + devolve o percentual em [0, 100].
[[nodiscard]] QString FormatSnapshotProgress(const QString& verb, uint64_t done_bytes,
                                             uint64_t total_bytes, int* out_percent = nullptr);

} // namespace Draw::Coop
