// Desfazer da sala do Draw Coop, sem rede. O anfitrião guarda como desfazer cada commit; aqui:
// (1) cada participante tem a própria cota — muitos traços de um não tiram da fila o traço de
// outro; (2) o teto de ladrilhos guardados tira primeiro os registros de quem mais guarda, nunca o
// que acabou de entrar; (3) do lado do convidado, uma edição de Linework não entra na fila de
// desfazer dele (o anfitrião não guarda como desfazê-la), e um traço comum entra; (4) um gesto em
// várias camadas só fica desfazível quando todos os commits dele chegaram, e um pedido recusado
// não deixa o gesto esperando para sempre.

#include "net/coop_authority.hpp"
#include "net/coop_replica.hpp"

#include <cassert>
#include <iostream>
#include <optional>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kCanvasSize = 512;
constexpr uint16_t kAna = 1;
constexpr uint16_t kBia = 2;
constexpr int kStrokePoints = 8;
constexpr int kManyStrokes = 70;   // mais que a cota de um participante
constexpr size_t kSmallBudget = 4;
constexpr int kAnaX = 40;          // ladrilho (0, 0)
constexpr int kAnaY = 40;
constexpr int kBiaX = 300;         // ladrilho (1, 1)
constexpr int kBiaY = 300;

BrushParams Pen() {
    BrushParams p;
    p.size = 10;
    p.hardness = 1;
    p.spacing = 0.1;
    p.stabilizer = StabilizerLevel::Off;
    return p;
}

struct Host {
    Canvas canvas{kCanvasSize, kCanvasSize, 300.0};
    CoopAuthority authority{canvas, RoomMode::Free};
    uint32_t next_ref = 0;

    [[nodiscard]] int32_t Layer() const { return canvas.GetLayer(0)->Id(); }

    // Um traço curto de `author` a partir de (x, y); devolve o seq do commit.
    uint64_t Stroke(uint16_t author, int x, int y) {
        const uint32_t ref = ++next_ref;
        const auto refused = authority.BeginRemoteStroke(author, StrokeBeginMsg{ref, Layer(), Pen(), Color32(0, 0, 0, 255)});
        assert(!refused);
        std::vector<StrokePoint> pts;
        for (int i = 0; i < kStrokePoints; ++i) {
            pts.emplace_back(Vec2(x + i * 3, y + i), 1.0);
        }
        authority.AddRemotePoints(author, StrokePointsMsg{ref, pts});
        const auto commit = authority.EndRemoteStroke(author, ref);
        assert(commit && !commit->tiles.empty());
        return commit->header.seq;
    }

    // nullopt = desfeito; senão o motivo da recusa.
    std::optional<RejectedReason> Undo(uint16_t author, uint64_t seq) {
        std::optional<RejectedReason> rejection;
        const auto commit = authority.ApplyUndoRequest(author, UndoRequestMsg{++next_ref, seq}, rejection);
        assert(commit.has_value() != rejection.has_value());
        return rejection;
    }

    [[nodiscard]] int Alpha(int x, int y) const { return canvas.GetLayer(0)->Grid().GetPixel(x, y).a; }
};

void TestQuotaPerAuthor() {
    std::cout << "[1] cota por participante: 70 traços de um não tiram da fila o traço do outro..." << std::endl;
    Host host;
    const uint64_t ana_seq = host.Stroke(kAna, kAnaX, kAnaY);
    assert(host.Alpha(kAnaX, kAnaY) > 0);
    std::vector<uint64_t> bia_seqs;
    for (int i = 0; i < kManyStrokes; ++i) {
        bia_seqs.push_back(host.Stroke(kBia, kBiaX, kBiaY));
    }
    assert(!host.Undo(kAna, ana_seq));
    assert(host.Alpha(kAnaX, kAnaY) == 0);

    // A cota da Bia guarda os últimos 64: o mais novo desfaz, o mais antigo já saiu.
    assert(!host.Undo(kBia, bia_seqs.back()));
    assert(host.Undo(kBia, bia_seqs.front()) == RejectedReason::Conflict);
    const size_t first_kept = bia_seqs.size() - kMaxUndoRecordsPerAuthor;
    assert(host.Undo(kBia, bia_seqs[first_kept - 1]) == RejectedReason::Conflict);
}

void TestTileBudget() {
    std::cout << "[2] teto de ladrilhos: sai o registro mais antigo de quem mais guarda..." << std::endl;
    Host host;
    host.authority.SetUndoTileBudget(kSmallBudget);
    // Tinta de antes nos dois ladrilhos: só ladrilho que existia ocupa memória no desfazer.
    host.canvas.GetLayer(0)->Grid().SetPixel(1, 1, Color32(9, 9, 9, 255));
    host.canvas.GetLayer(0)->Grid().SetPixel(kBiaX - 20, kBiaY - 20, Color32(9, 9, 9, 255));

    const uint64_t ana_seq = host.Stroke(kAna, kAnaX, kAnaY);
    std::vector<uint64_t> bia_seqs;
    for (int i = 0; i < kManyStrokes; ++i) {
        bia_seqs.push_back(host.Stroke(kBia, kBiaX, kBiaY));
    }
    // Ana guarda 1 ladrilho, Bia ficou com os 3 mais novos (1 + 3 = teto).
    assert(!host.Undo(kBia, bia_seqs.back()));
    assert(host.Undo(kBia, bia_seqs.front()) == RejectedReason::Conflict);
    assert(host.Undo(kBia, bia_seqs[bia_seqs.size() - kSmallBudget]) == RejectedReason::Conflict);
    assert(!host.Undo(kAna, ana_seq));
    assert(host.Alpha(kAnaX, kAnaY) == 0 && host.Alpha(1, 1) > 0);

    // Um registro sozinho maior que o teto não é jogado fora: o que acabou de entrar fica.
    Host tight;
    tight.authority.SetUndoTileBudget(0);
    tight.canvas.GetLayer(0)->Grid().SetPixel(1, 1, Color32(9, 9, 9, 255));
    const uint64_t only = tight.Stroke(kAna, kAnaX, kAnaY);
    assert(!tight.Undo(kAna, only));
}

void TestRedoBudget() {
    std::cout << "[2b] refazer tem o mesmo teto: abuso de um nao tira o refazer do outro..." << std::endl;
    constexpr int kSteps = 5;
    Host host;
    host.canvas.GetLayer(0)->Grid().SetPixel(1, 1, Color32(9, 9, 9, 255));
    host.canvas.GetLayer(0)->Grid().SetPixel(kBiaX - 20, kBiaY - 20, Color32(9, 9, 9, 255));
    const auto undo = [&host](uint16_t author, uint64_t seq) {
        std::optional<RejectedReason> rejection;
        const auto commit = host.authority.ApplyUndoRequest(author, UndoRequestMsg{++host.next_ref, seq}, rejection);
        assert(commit);
        return commit->header.seq;
    };
    const auto redo = [&host](uint16_t author, uint64_t seq) {
        std::optional<RejectedReason> rejection;
        const auto commit = host.authority.ApplyRedoRequest(author, RedoRequestMsg{++host.next_ref, seq}, rejection);
        return commit.has_value();
    };
    const uint64_t ana_seq = host.Stroke(kAna, kAnaX, kAnaY);
    std::vector<uint64_t> bia_seqs;
    for (int i = 0; i < kSteps; ++i) {
        bia_seqs.push_back(host.Stroke(kBia, kBiaX, kBiaY));
    }
    // Cada refazer guarda 2 ladrilhos (o que devolve e o de antes): cabem 3 registros.
    host.authority.SetUndoTileBudget(6);
    const uint64_t ana_undo = undo(kAna, ana_seq);
    std::vector<uint64_t> bia_undos;
    for (auto it = bia_seqs.rbegin(); it != bia_seqs.rend(); ++it) {
        bia_undos.push_back(undo(kBia, *it));
    }
    assert(redo(kAna, ana_undo) && host.Alpha(kAnaX, kAnaY) > 0);
    assert(redo(kBia, bia_undos[kSteps - 1]) && redo(kBia, bia_undos[kSteps - 2]));
    assert(!redo(kBia, bia_undos[kSteps - 3]));   // saiu pelo teto
}

void TestGuestGrowthIsBounded() {
    std::cout << "[2c] duplicar e criar camadas: o convidado tem limite, o anfitriao nao..." << std::endl;
    constexpr size_t kCopies = 32;   // folha de 4 ladrilhos, camada de 1: 8 folhas = 32 copias
    Host host;
    host.authority.SetGuestCopyTiles(0);
    host.canvas.GetLayer(0)->Grid().SetPixel(1, 1, Color32(9, 9, 9, 255));
    std::optional<RejectedReason> rejection;
    for (size_t i = 0; i < kCopies; ++i) {
        assert(host.authority.Duplicate(kAna, host.Layer(), rejection));
    }
    const size_t before = host.canvas.LayerCount();
    assert(!host.authority.Duplicate(kAna, host.Layer(), rejection) && rejection == RejectedReason::Invalid);
    assert(host.canvas.LayerCount() == before);
    assert(host.authority.Duplicate(kBia, host.Layer(), rejection));      // a conta e de cada um
    assert(host.authority.Duplicate(kHostId, host.Layer(), rejection));

    LayerOpRequestMsg add;
    add.op = LayerOpKind::Add;
    while (host.canvas.LayerCount() < kMaxGuestLayerCount) {
        assert(host.authority.AddLayer(kAna, add, rejection));
    }
    assert(!host.authority.AddLayer(kAna, add, rejection) && rejection == RejectedReason::Invalid);
    LayerEditRequestMsg folder;
    LayerEdit edit;
    edit.id = -1;
    edit.fields = kEditNewFolder;
    edit.value.type = LayerType::Folder;
    folder.edits.push_back(edit);
    std::vector<int32_t> created;
    assert(host.authority.EditLayers(kAna, folder, created) == RejectedReason::Invalid);
    assert(host.canvas.LayerCount() == kMaxGuestLayerCount);
    assert(host.authority.AddLayer(kHostId, add, rejection));
}

void TestSpectatorCannotAddLayer() {
    std::cout << "[2d] espectador nao cria camada..." << std::endl;
    Host host;
    host.authority.SetSpectator(kAna, true);
    LayerOpRequestMsg add;
    add.op = LayerOpKind::Add;
    std::optional<RejectedReason> rejection;
    assert(!host.authority.AddLayer(kAna, add, rejection) && rejection == RejectedReason::NotAllowed);
}

// Um commit de traço meu, de um ladrilho vazio, entregue à réplica.
void DeliverOwnStroke(CoopReplica& replica, uint64_t seq, int32_t layer_id) {
    CommitMsg header;
    header.seq = seq;
    header.author = replica.MyId();
    header.client_ref = static_cast<uint32_t>(seq);
    header.kind = CommitKind::Stroke;
    header.layer_id = layer_id;
    header.tile_count = 1;
    std::optional<AppliedCommit> applied;
    const bool began = replica.BeginCommit(header, applied);
    assert(began && !applied);
    CommitTileMsg tile;
    tile.seq = seq;
    tile.version = 1;
    const bool added = replica.AddCommitTile(tile, applied);
    assert(added && applied);
}

void TestLineworkStaysOutOfGuestQueue() {
    std::cout << "[3] convidado: edição de Linework não entra na fila de desfazer; traço comum entra..." << std::endl;
    Canvas canvas(kCanvasSize, kCanvasSize, 300.0);
    canvas.AddLayer("Linework", LayerType::VectorLinework);
    const int32_t raster = canvas.GetLayer(0)->Id();
    const int32_t linework = canvas.GetLayer(1)->Id();
    assert(canvas.GetLayer(1)->IsLinework());
    CoopReplica replica(canvas, kAna);

    DeliverOwnStroke(replica, 1, linework);
    assert(!replica.HasOwnUndo());
    DeliverOwnStroke(replica, 2, raster);
    assert(replica.HasOwnUndo());
    const bool asked = replica.AskUndo();
    const auto ready = replica.TakeReadyRequest();
    assert(asked && ready && ready->unit.seqs == std::vector<uint64_t>{2});
    assert(!replica.HasOwnUndo());
}

void TestGestureWaitsForAllItsCommits() {
    std::cout << "[4] gesto em várias camadas: desfazer só com todos os commits confirmados..." << std::endl;
    CoopUndoUnits units;
    assert(!units.LastComplete());
    units.Tag(1, false);   // primeira camada do gesto
    units.Tag(2, true);    // segunda camada, mesmo gesto
    units.Add(1, 10);
    assert(!units.Empty() && !units.LastComplete());   // falta o commit da segunda camada
    units.Add(2, 11);
    assert(units.LastComplete());
    assert(units.PopLast() == (std::vector<uint64_t>{11, 10}));

    units.Tag(3, false);
    units.Tag(4, true);
    units.Add(3, 12);
    assert(!units.LastComplete());
    units.Forget(4);       // o anfitrião recusou a segunda camada
    assert(units.LastComplete());
    assert(units.PopLast() == std::vector<uint64_t>{12});
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestQuotaPerAuthor();
    TestTileBudget();
    TestRedoBudget();
    TestGuestGrowthIsBounded();
    TestSpectatorCannotAddLayer();
    TestLineworkStaysOutOfGuestQueue();
    TestGestureWaitsForAllItsCommits();
    std::cout << "CoopUndoQuota OK\n";
    return 0;
}
