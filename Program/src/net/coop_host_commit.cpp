// CoopHost: difusão de um commit, participante a participante. Separado de coop_host_edit.cpp (teto
// G5). O autor recebe só uma confirmação do que já tem; os outros, a diferença ou o ladrilho
// inteiro; e o que um commit mais novo já substitui sai da fila de quem está atrasado.

#include "coop_host.hpp"
#include "coop_tiles.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace Draw::Coop {

namespace {

// Abaixo disto esperando na fila, nem tenta trocar a diferença pelo ladrilho inteiro: compactar o
// ladrilho custaria mais que o que sai da fila.
constexpr size_t kSupersedeMinBytes = 16 * 1024;

SharedFrame TileFrame(const CommitTileMsg& msg) {
    return std::make_shared<const Bytes>(EncodeFrame(MsgType::CommitTile, Encode(msg)));
}

// O mesmo ladrilho, no mesmo lugar da fila, sem os pixels.
SharedFrame SupersededFrame(const CommitTileAddress& address) {
    CommitTileMsg msg;
    msg.seq = address.seq;
    msg.layer_id = address.layer_id;
    msg.tx = address.tx;
    msg.ty = address.ty;
    msg.version = address.version;
    msg.encoding = TileEncoding::Superseded;
    return TileFrame(msg);
}

bool CarriesContent(TileEncoding encoding) noexcept {
    return encoding != TileEncoding::Same && encoding != TileEncoding::Superseded;
}

} // namespace

// Um ladrilho do commit nas formas em que pode ir; cada uma é codificada só se alguém precisar.
struct CoopHost::CommitTileFrames {
    const Tile* tile = nullptr;
    CommitTileMsg msg;         // como vai à maioria: diferença, inteiro ou vazio
    SharedFrame shared;
    SharedFrame whole;
    SharedFrame confirmation;
    bool author_has = false;

    [[nodiscard]] bool SelfContained() const noexcept { return msg.encoding != TileEncoding::ZlibXor; }
    const SharedFrame& Whole() {
        if (!whole) {
            if (SelfContained()) {
                whole = shared;
            } else {
                CommitTileMsg full = msg;
                full.content_crc = 0;
                EncodeTilePayload(tile, full.encoding, full.data);
                whole = TileFrame(full);
            }
        }
        return whole;
    }
    const SharedFrame& Confirmation() {
        if (!confirmation) {
            CommitTileMsg same = msg;
            same.encoding = TileEncoding::Same;
            same.data.clear();
            same.content_crc = TileCrc32(*tile);
            confirmation = TileFrame(same);
        }
        return confirmation;
    }
};

void CoopHost::BroadcastCommit(const CommitResult& commit) {
    const int32_t layer_id = commit.header.layer_id;
    const Layer* layer = FindPlaneLayer(std::as_const(*config_.document), layer_id);
    const bool wet_plane = layer && !IsMaskPlane(layer_id);   // a máscara não tem umidade
    // Mover por comando: só o cabeçalho. `commit.tiles` continua dizendo o que repintar.
    std::vector<CommitTileFrames> tiles(commit.header.move.Any() ? 0 : commit.tiles.size());
    // Cada ladrilho comprime sozinho: num traço largo são centenas, e um núcleo só levava 70 ms ou mais.
    const int count = static_cast<int>(tiles.size());
    #pragma omp parallel for schedule(dynamic, 1) num_threads(EncodeThreads()) if(count >= kParallelEncodeMinTiles)
    for (int i = 0; i < count; ++i) {
        const size_t index = static_cast<size_t>(i);
        CommitTileFrames& t = tiles[index];
        const auto [tx, ty] = commit.tiles[index];
        t.msg.seq = commit.header.seq;
        t.msg.layer_id = layer_id;
        t.msg.tx = tx;
        t.msg.ty = ty;
        t.msg.version = commit.versions[index];
        t.tile = layer ? PlaneGrid(*layer, layer_id).GetTile(tx, ty) : nullptr;
        // Só a diferença, quando o commit traz o conteúdo de antes que todos têm (protocolo 9).
        const Tile* previous = index < commit.previous.size() ? commit.previous[index].get() : nullptr;
        if (commit.header.kind == CommitKind::Stroke) {
            EncodeCommitPixels(t.tile, previous, t.msg);   // um traço muda pouco: não paga duas compactações
        } else {
            EncodeSmallestPixels(t.tile, previous, t.msg.encoding, t.msg.data, t.msg.content_crc);
        }
        EncodeTilePayload(wet_plane ? layer->WetGrid().GetTile(tx, ty) : nullptr, t.msg.wet_encoding, t.msg.wet_data);
        // Ladrilho que ficou vazio já vai em poucos bytes: não precisa de confirmação.
        t.author_has = index < commit.author_has.size() && commit.author_has[index] != 0 &&
                       t.msg.encoding != TileEncoding::Empty;
        t.shared = TileFrame(t.msg);
    }
    for (const CommitTileFrames& t : tiles) {
        commit_counters_.pixel_bytes += t.msg.data.size();
        ++(t.SelfContained() ? commit_counters_.full_tiles : commit_counters_.diff_tiles);
    }

    const SharedFrame header = std::make_shared<const Bytes>(EncodeFrame(MsgType::Commit, Encode(commit.header)));
    for (auto& [key, peer] : peers_) {
        if (peer.final_close) {
            continue;
        }
        if (peer.stage == Stage::AwaitReady && peer.snapshot) {
            // Entrando: vai depois do documento, em ordem (ver BroadcastEdit).
            peer.snapshot->QueueEdit(header);
            for (const CommitTileFrames& t : tiles) {
                peer.snapshot->QueueEdit(t.shared);
            }
        } else if (peer.stage == Stage::Ready || peer.stage == Stage::AwaitReady) {
            const bool is_author = peer.info.peer_id == commit.header.author;
            const std::vector<SharedFrame> chosen = ChooseCommitFrames(tiles, is_author, peer.link, peer.conn.get());
            SendReliable(peer, header);
            for (const SharedFrame& frame : chosen) {
                SendReliable(peer, frame);
            }
        }
    }
    for (auto& [peer_id, suspended] : suspended_) {
        if (!suspended.was_ready) {
            continue;
        }
        const bool is_author = peer_id == commit.header.author;
        const std::vector<SharedFrame> chosen = ChooseCommitFrames(tiles, is_author, suspended.link, nullptr);
        (void)suspended.link.outbox.Push(header);
        for (const SharedFrame& frame : chosen) {
            (void)suspended.link.outbox.Push(frame);
        }
    }

    if (commit.header.kind == CommitKind::Stroke && commit.header.author != kHostPeerId) {
        emit remoteStrokeCommitted(commit.header.author, commit.header.client_ref);
    }
    // Filas de undo/redo do ANFITRIAO: so os commits dele entram (os de convidados ficam
    // na CoopReplica de cada um). BroadcastCommit e o ponto unico por onde todos passam.
    if (commit.header.author == kHostPeerId) {
        if (commit.header.kind == CommitKind::Undo) {
            RecordHostRedo(commit);
        } else if (commit.header.kind == CommitKind::Redo) {
            RecordHostUndo(commit);
        }
    }
    emit tilesChanged(commit.header.layer_id, commit.tiles);
    if (commit.header.mask_state != MaskState::Unchanged) {
        emit layersChanged(-1);   // a máscara surgiu, saiu ou foi ligada: o painel e a tela inteira mudam
    }
}

std::vector<SharedFrame> CoopHost::ChooseCommitFrames(std::vector<CommitTileFrames>& tiles, bool is_author,
                                                      LinkState& link, CoopConnection* conn) {
    // O que ainda espera para este participante em cada ladrilho deste commit. Sem conexão (caiu e
    // pode voltar) a fila é a dos quadros não confirmados.
    const bool backlog = conn ? conn->HasWaiting() : link.outbox.PendingFrames() > 0;
    struct Waiting {
        size_t bytes = 0;         // tudo o que espera no ladrilho
        size_t replaceable = 0;   // só o que veio depois do último mover: o que vem antes dele ainda vai andar
    };
    std::unordered_map<uint64_t, Waiting> waiting_tiles;
    const auto key_of = [](int32_t tx, int32_t ty) { return SparseGrid::MakeKey(tx, ty); };
    if (backlog && !tiles.empty()) {
        for (const CommitTileFrames& t : tiles) {
            waiting_tiles.emplace(key_of(t.msg.tx, t.msg.ty), Waiting{});
        }
        const int32_t layer_id = tiles.front().msg.layer_id;
        const auto measure = [&](const SharedFrame& frame) {
            if (PeekCommitMove(*frame) == layer_id) {
                for (auto& [key, waiting] : waiting_tiles) {
                    waiting.replaceable = 0;
                }
                return frame;
            }
            const auto address = PeekCommitTile(*frame);
            if (address && address->layer_id == layer_id && CarriesContent(address->encoding)) {
                const auto it = waiting_tiles.find(key_of(address->tx, address->ty));
                if (it != waiting_tiles.end()) {
                    it->second.bytes += frame->size();
                    it->second.replaceable += frame->size();
                }
            }
            return frame;
        };
        conn ? conn->RewriteWaiting(measure) : link.outbox.Rewrite(measure);
    }

    std::vector<SharedFrame> chosen;
    chosen.reserve(tiles.size());
    std::unordered_set<uint64_t> superseded;
    for (CommitTileFrames& t : tiles) {
        const uint64_t key = key_of(t.msg.tx, t.msg.ty);
        const auto it = waiting_tiles.find(key);
        const Waiting waiting = it != waiting_tiles.end() ? it->second : Waiting{};
        if (is_author && t.author_has && waiting.bytes == 0) {
            chosen.push_back(t.Confirmation());
            ++commit_counters_.confirmed_tiles;
            continue;
        }
        // Inteiro no lugar de tudo que espera neste ladrilho, quando isso pesa menos.
        const size_t queued = waiting.replaceable + t.shared->size();
        const bool replace = waiting.replaceable > 0 &&
                             (t.SelfContained() || (queued >= kSupersedeMinBytes && t.Whole()->size() < queued));
        if (replace) {
            superseded.insert(key);
        }
        chosen.push_back(replace ? t.Whole() : t.shared);
    }
    if (!superseded.empty()) {
        DropSupersededTiles(tiles.front().msg.layer_id, superseded, link, conn);
    }
    return chosen;
}

void CoopHost::DropSupersededTiles(int32_t layer_id, const std::unordered_set<uint64_t>& tiles,
                                   LinkState& link, CoopConnection* conn) {
    std::unordered_map<const Bytes*, SharedFrame> swapped;
    size_t moves_ahead = 0;   // movers do plano ainda na fila: um ladrilho antes deles é o que eles deslocam
    const auto count_moves = [&](const SharedFrame& frame) {
        moves_ahead += PeekCommitMove(*frame) == layer_id ? 1 : 0;
        return frame;
    };
    conn ? conn->RewriteWaiting(count_moves) : link.outbox.Rewrite(count_moves);
    const auto replace = [&](const SharedFrame& frame) -> SharedFrame {
        if (PeekCommitMove(*frame) == layer_id) {
            --moves_ahead;
            return frame;
        }
        const auto address = PeekCommitTile(*frame);
        if (moves_ahead > 0 || !address || address->layer_id != layer_id || !CarriesContent(address->encoding) ||
            tiles.count(SparseGrid::MakeKey(address->tx, address->ty)) == 0) {
            return frame;
        }
        ++commit_counters_.superseded_tiles;
        SharedFrame empty = SupersededFrame(*address);
        swapped.emplace(frame.get(), empty);
        return empty;
    };
    if (!conn) {
        link.outbox.Rewrite(replace);
        return;
    }
    conn->RewriteWaiting([&](const SharedFrame& frame) -> SharedFrame {
        // O checksum que espera foi calculado com o ladrilho que agora não vai: ele não bateria e
        // faria o participante pedir a camada inteira. É periódico; o próximo confere.
        if (FrameTypeOf(*frame) == MsgType::LayerChecksum) {
            return nullptr;
        }
        return replace(frame);
    });
    // Se a conexão cair, o reenvio sai da fila de confirmação: ela guarda os mesmos quadros.
    link.outbox.Rewrite([&swapped](const SharedFrame& frame) {
        const auto it = swapped.find(frame.get());
        return it != swapped.end() ? it->second : frame;
    });
}

} // namespace Draw::Coop
