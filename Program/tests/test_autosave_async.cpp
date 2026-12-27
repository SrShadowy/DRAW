#include "../src/ui/document/autosave_manager.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/tiles/tile.hpp"
#include "../src/io/draw_io.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThreadPool>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <vector>

using namespace Draw;
using Clock = std::chrono::steady_clock;

namespace {

double MsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

double Median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

void DrainWorkers() {
    QThreadPool::globalInstance()->waitForDone();
    for (int i = 0; i < 20; ++i) {
        QApplication::processEvents();
    }
}

// Ladrilhos de dados pseudoaleatorios deterministicos: zlib nao consegue comprimir, entao o custo de
// serializacao aparece. Grande (8x8 = 16 MB, ~185 ms por gravacao) so onde a gravacao precisa estar em
// andamento durante a conferencia (comparacao antes/depois, pintar durante a gravacao); pequeno (2x2)
// nos testes de sinais e contagem, que passam pelo laco de eventos de qualquer jeito.
constexpr int kLargeTilesPerSide = 8;
constexpr int kSmallTilesPerSide = 2;

Canvas MakeCanvas(int tiles_per_side) {
    Canvas canvas(2048, 2048, 300.0);
    Layer* layer = canvas.ActiveLayer();
    assert(layer);
    uint32_t seed = 12345u;
    for (int ty = 0; ty < tiles_per_side; ++ty) {
        for (int tx = 0; tx < tiles_per_side; ++tx) {
            Tile* tile = layer->Grid().GetOrCreateTile(tx, ty);
            Color32* data = tile->Data();
            for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                seed = seed * 1664525u + 1013904223u;
                data[i] = Color32(static_cast<uint8_t>(seed & 0xFFu),
                                  static_cast<uint8_t>((seed >> 8) & 0xFFu),
                                  static_cast<uint8_t>((seed >> 16) & 0xFFu), 255);
            }
            tile->MarkDirty();
        }
    }
    return canvas;
}

QString SnapshotPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + "/autosave/snapshot_0.draw";
}

} // namespace

// Mediana de 3 por lado: a diferenca e de ordens de grandeza (~185 ms contra ~0,1 ms).
constexpr int kBenchRuns = 3;

static void TestUiNoLongerBlocks() {
    std::cout << "[Teste 1] SaveSnapshot nao bloqueia a UI (antes/depois, mesmo cenario)..." << std::endl;
    const Canvas canvas = MakeCanvas(kLargeTilesPerSide);
    const std::string direct_path = "/tmp/DRAW/autosave_direct.draw";

    // "antes": exatamente o que o autosave sincrono fazia — DrawIO::Save na thread da UI.
    std::vector<double> direct;
    for (int i = 0; i < kBenchRuns; ++i) {
        std::remove(direct_path.c_str());
        const auto t0 = Clock::now();
        const Status st = DrawIO::Save(direct_path, canvas);
        direct.push_back(MsSince(t0));
        assert(IsOk(st));
    }

    // "depois": SaveSnapshot so faz a copia profunda + escalona o worker.
    AutosaveManager manager;
    std::vector<double> async;
    for (int i = 0; i < kBenchRuns; ++i) {
        QFile::remove(SnapshotPath());
        const auto t0 = Clock::now();
        const bool scheduled = manager.SaveSnapshot(0, "Doc", "", canvas);
        async.push_back(MsSince(t0));
        assert(scheduled);
        DrainWorkers();
    }

    const double before = Median(direct);
    const double after = Median(async);
    std::printf("  UI bloqueada: antes p50=%.1f ms | depois p50=%.1f ms (%.1fx)\n",
                before, after, before / std::max(0.01, after));
    assert(after < before);
    assert(manager.PendingSnapshots() == 0);
}

static void TestSignalsAndFileContent() {
    std::cout << "[Teste 2] Sinais na ordem e snapshot recarregavel..." << std::endl;
    const Canvas canvas = MakeCanvas(kSmallTilesPerSide);
    AutosaveManager manager;

    int started = 0;
    int finished = 0;
    int all_finished = 0;
    bool last_success = false;
    QObject::connect(&manager, &AutosaveManager::SnapshotSaveStarted, [&](int) { ++started; });
    QObject::connect(&manager, &AutosaveManager::SnapshotSaveFinished,
                     [&](int, bool ok) { ++finished; last_success = ok; });
    QObject::connect(&manager, &AutosaveManager::AllSnapshotsFinished, [&]() { ++all_finished; });

    assert(manager.SaveSnapshot(0, "Documento", "/tmp/original.draw", canvas));
    assert(started == 1);
    assert(finished == 0);           // ainda na thread da UI: worker nao voltou
    assert(manager.PendingSnapshots() == 1);

    DrainWorkers();
    assert(finished == 1);
    assert(last_success);
    assert(all_finished == 1);
    assert(manager.PendingSnapshots() == 0);
    assert(QFile::exists(SnapshotPath()));

    Canvas reloaded(1, 1);
    assert(IsOk(DrawIO::Load(SnapshotPath().toStdString(), reloaded)));
    assert(reloaded.GetLayer(0)->Grid().GetPixel(100, 100) ==
           canvas.GetLayer(0)->Grid().GetPixel(100, 100));
    assert(manager.GetRecoveryDocuments().size() == 1);
}

static void TestMultipleDocumentsWaitForAll() {
    std::cout << "[Teste 3] AllSnapshotsFinished so apos TODOS os workers..." << std::endl;
    const Canvas canvas = MakeCanvas(kSmallTilesPerSide);
    AutosaveManager manager;
    int all_finished = 0;
    QObject::connect(&manager, &AutosaveManager::AllSnapshotsFinished, [&]() { ++all_finished; });

    assert(manager.SaveSnapshot(0, "A", "", canvas));
    assert(manager.SaveSnapshot(1, "B", "", canvas));
    assert(manager.PendingSnapshots() == 2);
    assert(all_finished == 0);

    DrainWorkers();
    assert(all_finished == 1);
    assert(manager.PendingSnapshots() == 0);
}

static void TestNoOverlappingSaveForSameDocument() {
    std::cout << "[Teste 4] Dois saves do mesmo documento nao colidem no .tmp..." << std::endl;
    const Canvas canvas = MakeCanvas(kSmallTilesPerSide);
    AutosaveManager manager;

    assert(manager.SaveSnapshot(0, "A", "", canvas));
    assert(!manager.SaveSnapshot(0, "A", "", canvas));   // pulado: worker anterior ainda em voo
    assert(manager.PendingSnapshots() == 1);

    DrainWorkers();
    assert(manager.PendingSnapshots() == 0);
    assert(manager.SaveSnapshot(0, "A", "", canvas));   // agora aceito novamente
    DrainWorkers();
    assert(manager.PendingSnapshots() == 0);
}

static void TestCleanShutdownWithWorkerInFlight() {
    std::cout << "[Teste 5] Shutdown limpo com worker em voo nao deixa snapshot orfao..." << std::endl;
    // Grande: a gravação (~185 ms) ainda está em andamento quando o encerramento começa.
    const Canvas canvas = MakeCanvas(kLargeTilesPerSide);
    AutosaveManager manager;

    assert(manager.SaveSnapshot(0, "A", "", canvas));
    // NAO drena antes: OnCleanShutdown precisa esperar o pool e limpar o arquivo do worker.
    manager.OnCleanShutdown();
    // Como no fim do app: o laço de eventos não roda mais, então o FinishSnapshot enfileirado (que
    // também apagaria o arquivo) não pode ser quem limpa. Só espera o worker e confere o disco.
    QThreadPool::globalInstance()->waitForDone();
    assert(!QFile::exists(SnapshotPath()));
    assert(!manager.HasUnrecoveredSession());
    assert(manager.PendingSnapshots() == 0);

    // Se o laço ainda rodar, o resultado atrasado do worker não recria nem registra o snapshot.
    DrainWorkers();
    assert(!QFile::exists(SnapshotPath()));
    assert(manager.GetRecoveryDocuments().empty());
}

// O timer do autosave bate com o app parado: documento sujo, mas igual ao último snapshot, não
// pede outro. Qualquer mudança (marcar modificado, revisão de ladrilho ou de camada) volta a pedir.
static void TestUnchangedDocumentIsNotResaved() {
    std::cout << "[Teste 6] Documento igual ao ultimo snapshot nao pede novo autosave..." << std::endl;
    Canvas canvas = MakeCanvas(kSmallTilesPerSide);
    AutosaveManager manager;
    const auto save_and_drain = [&]() {
        assert(manager.SaveSnapshot(0, "A", "", canvas));
        assert(!manager.HasChangedSinceSnapshot(0, canvas));   // vale desde o agendamento
        DrainWorkers();
        assert(!manager.HasChangedSinceSnapshot(0, canvas));
    };

    canvas.SetModified(true);
    assert(manager.HasChangedSinceSnapshot(0, canvas));   // nunca teve snapshot
    save_and_drain();

    canvas.SetModified(true);   // outro traço: continua sujo, mas mudou de novo
    assert(manager.HasChangedSinceSnapshot(0, canvas));
    save_and_drain();

    canvas.ActiveLayer()->Grid().GetTile(0, 0)->MarkDirty();   // só a revisão do ladrilho
    assert(manager.HasChangedSinceSnapshot(0, canvas));
    save_and_drain();

    canvas.ActiveLayer()->SetOpacity(0.5f);   // só a revisão da camada
    assert(manager.HasChangedSinceSnapshot(0, canvas));
    save_and_drain();

    Canvas other(64, 64, 300.0);   // outro documento ocupando o mesmo índice
    assert(manager.HasChangedSinceSnapshot(0, other));

    manager.OnDocumentSaved(0);   // o snapshot foi removido: o próximo estado sujo grava de novo
    assert(manager.HasChangedSinceSnapshot(0, canvas));
    manager.OnCleanShutdown();
}

// O worker grava o snapshot enquanto a interface continua pintando. O snapshot divide os ladrilhos
// com o documento (copiados só na escrita): o arquivo tem de sair com o estado do instante do
// snapshot, e o documento vivo com a pintura nova.
static void TestSnapshotKeepsStateWhilePainting() {
    std::cout << "[Teste 7] Pintar durante a gravacao nao muda o snapshot gravado..." << std::endl;
    constexpr int kTilesPerSide = kLargeTilesPerSide;
    const Canvas expected = MakeCanvas(kTilesPerSide);   // determinístico: o estado do instante do snapshot
    Canvas canvas = MakeCanvas(kTilesPerSide);
    AutosaveManager manager;
    assert(manager.SaveSnapshot(0, "A", "", canvas));

    // Sem dar tempo ao worker: pinta por cima de TODOS os ladrilhos na thread da interface.
    const Color32 fresh(1, 2, 3, 255);
    for (int ty = 0; ty < kTilesPerSide; ++ty) {
        for (int tx = 0; tx < kTilesPerSide; ++tx) {
            Tile* tile = canvas.ActiveLayer()->Grid().GetOrCreateTile(tx, ty);
            std::fill_n(tile->Data(), Tile::PIXEL_COUNT, fresh);
            tile->MarkDirty();
        }
    }
    DrainWorkers();

    Canvas reloaded(1, 1);
    assert(IsOk(DrawIO::Load(SnapshotPath().toStdString(), reloaded)));
    for (int ty = 0; ty < kTilesPerSide; ++ty) {
        for (int tx = 0; tx < kTilesPerSide; ++tx) {
            const Tile* saved = reloaded.GetLayer(0)->Grid().GetTile(tx, ty);
            const Tile* wanted = expected.GetLayer(0)->Grid().GetTile(tx, ty);
            assert(saved != nullptr && wanted != nullptr);
            assert(std::equal(saved->Data(), saved->Data() + Tile::PIXEL_COUNT, wanted->Data()));
            assert(canvas.GetLayer(0)->Grid().GetPixel(tx * Tile::SIZE + 7, ty * Tile::SIZE + 9) == fresh);
        }
    }
    manager.OnCleanShutdown();
}

static void TestJournalRejectsPathsOutsideAutosave() {
    std::cout << "[Teste 8] Diario com caminho fora da pasta de autosave e ignorado..." << std::endl;
    const QString app_data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString autosave_dir = app_data + "/autosave";
    const QString journal_path = app_data + "/session_journal.json";
    const QString decoy_path = app_data + "/vitima.txt";
    const QString legit_path = autosave_dir + "/snapshot_99.draw";

    QDir().mkpath(autosave_dir);
    {
        QFile f(decoy_path);
        assert(f.open(QIODevice::WriteOnly));
        f.write("nao apague");
    }
    {
        QFile f(legit_path);
        assert(f.open(QIODevice::WriteOnly));
        f.write("snapshot");
    }

    QJsonObject root;
    root["session_active"] = true;
    QJsonArray docs;
    QJsonObject outside;
    outside["autosave_path"] = autosave_dir + "/../vitima.txt";
    outside["original_path"] = "";
    outside["title"] = "fora";
    outside["timestamp"] = 1;
    docs.append(outside);
    QJsonObject inside;
#ifdef Q_OS_WIN
    const QString written_path = legit_path.toUpper();   // a mesma pasta, escrita com outra caixa
#else
    const QString written_path = legit_path;
#endif
    inside["autosave_path"] = written_path;
    inside["original_path"] = "";
    inside["title"] = "dentro";
    inside["timestamp"] = 2;
    docs.append(inside);
    root["documents"] = docs;
    {
        QFile f(journal_path);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(QJsonDocument(root).toJson());
    }

    AutosaveManager manager;
    const auto recovered = manager.GetRecoveryDocuments();
    assert(recovered.size() == 1);
    assert(recovered[0].autosave_path == written_path);

    manager.DiscardRecovery();
    assert(QFile::exists(decoy_path));
    assert(!QFile::exists(legit_path));
    assert(!QFile::exists(journal_path));
    QFile::remove(decoy_path);
}

static QStringList RecoveryTitles(const AutosaveManager& manager) {
    QStringList titles;
    for (const RecoveryDocument& doc : manager.GetRecoveryDocuments()) {
        titles << doc.title;
    }
    titles.sort();
    return titles;
}

// Fechar uma aba muda a posição das outras, não a identidade: salvar o que sobrou limpa tudo dele.
static void TestClosedTabLeavesNoOldSnapshot() {
    std::cout << "[Teste 9] Fechar uma aba nao deixa autosave velho das outras..." << std::endl;
    const Canvas canvas = MakeCanvas(kSmallTilesPerSide);
    AutosaveManager manager;
    const int a = AutosaveManager::NextDocumentKey();
    const int b = AutosaveManager::NextDocumentKey();
    assert(a != b);
    assert(manager.SaveSnapshot(a, "A", "", canvas) && manager.SaveSnapshot(b, "B", "", canvas));
    DrainWorkers();
    manager.OnDocumentClosed(a);
    assert(manager.SaveSnapshot(b, "B", "", canvas));
    DrainWorkers();
    assert(RecoveryTitles(manager) == QStringList{"B"});
    manager.OnDocumentSaved(b);
    assert(RecoveryTitles(manager).isEmpty());
    const QDir dir(QFileInfo(SnapshotPath()).path());
    assert(dir.entryList({"snapshot_*"}, QDir::Files).isEmpty());   // nem os .bak
    manager.OnCleanShutdown();
}

static void TestTwoWindowsDoNotShareAutosave() {
    std::cout << "[Teste 10] Duas janelas abertas: uma nao mexe no autosave da outra..." << std::endl;
    const Canvas canvas = MakeCanvas(kSmallTilesPerSide);
    {
        AutosaveManager first;
        assert(first.SaveSnapshot(0, "Primeira", "", canvas));
        DrainWorkers();
        {
            AutosaveManager second;
            assert(!second.HasUnrecoveredSession());   // a outra está aberta, não caiu
            assert(second.SaveSnapshot(0, "Segunda", "", canvas));
            DrainWorkers();
            second.DiscardRecovery();
            second.OnCleanShutdown();
        }
        assert(RecoveryTitles(first) == QStringList{"Primeira"});

        AutosaveManager crashed;
        assert(crashed.SaveSnapshot(0, "Caiu", "", canvas));
        DrainWorkers();
    }   // as duas somem sem encerrar, como numa queda

    AutosaveManager next;
    assert(next.HasUnrecoveredSession());
    assert(RecoveryTitles(next) == (QStringList{"Caiu", "Primeira"}));
    {
        AutosaveManager other;   // aberta junto: não oferece o que a primeira já está recuperando
        assert(!other.HasUnrecoveredSession());
        other.OnCleanShutdown();
    }
    const auto docs = next.GetRecoveryDocuments();
    for (const RecoveryDocument& doc : docs) {
        Canvas reloaded(1, 1);
        assert(IsOk(DrawIO::Load(doc.autosave_path.toStdString(), reloaded)));
        next.MarkRecovered(doc);
    }
    next.OnCleanShutdown();
    for (const RecoveryDocument& doc : docs) {
        assert(!QFile::exists(doc.autosave_path));
    }
    assert(!AutosaveManager().HasUnrecoveredSession());
}

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);

    TestUiNoLongerBlocks();
    TestSignalsAndFileContent();
    TestMultipleDocumentsWaitForAll();
    TestNoOverlappingSaveForSameDocument();
    TestCleanShutdownWithWorkerInFlight();
    TestUnchangedDocumentIsNotResaved();
    TestSnapshotKeepsStateWhilePainting();
    TestJournalRejectsPathsOutsideAutosave();
    TestClosedTabLeavesNoOldSnapshot();
    TestTwoWindowsDoNotShareAutosave();
    std::cout << "AutosaveAsync: todos os testes passaram." << std::endl;
    return 0;
}
