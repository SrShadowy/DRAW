#pragma once

#include "../../io/brush_state_store.hpp"
#include "../../io/layout_state_io.hpp"
#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>

namespace Draw {

inline constexpr int kLayoutSaveDebounceMs = 250;

// Ponte Qt entre a janela principal (StartMain) e os repositórios binários Nível 1 e Nível 2.
class WorkspaceLayoutStore : public QObject {
    Q_OBJECT

public:
    using SnapshotProvider = std::function<LayoutSnapshot()>;
    // F9b: chamado sempre que o layout e gravado (agora ou no flush). Mantem o perfil ativo
    // sincronizado com draw_layout.bin sem um segundo conjunto de gatilhos: os dois arquivos
    // observam os MESMOS eventos da janela.
    using PersistHook = std::function<void()>;

    explicit WorkspaceLayoutStore(QObject* parent = nullptr);
    ~WorkspaceLayoutStore() override;

    bool Initialize(const QString& data_dir = {});
    void SetSnapshotProvider(SnapshotProvider provider);
    void SetPersistHook(PersistHook hook);

    [[nodiscard]] BrushStateStore& BrushStore() noexcept { return brush_store_; }
    [[nodiscard]] const BrushStateStore& BrushStore() const noexcept { return brush_store_; }
    [[nodiscard]] const QString& LayoutFilePath() const noexcept { return layout_path_; }
    [[nodiscard]] const QString& BrushFilePath() const noexcept { return brush_path_; }

    bool LoadWithLegacyFallback(LayoutSnapshot& out_snapshot) const;

    void ScheduleSave();
    void SaveLayoutNow(const LayoutSnapshot& snapshot);
    void FlushPendingSave();   // volta com o arquivo gravado
    void FlushAll();

private:
    // O que o relógio chama: copia o estado agora e grava em segundo plano (BackgroundSave).
    void PostPendingSave();
    void NotifyPersist();

    QString layout_path_;
    QString brush_path_;
    BrushStateStore brush_store_;
    QTimer* save_timer_ = nullptr;
    SnapshotProvider snapshot_provider_;
    PersistHook persist_hook_;
    bool has_pending_save_ = false;
};

} // namespace Draw
