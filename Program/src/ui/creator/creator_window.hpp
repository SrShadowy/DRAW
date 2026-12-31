#pragma once

#include "creator_model.hpp"
#include <QMainWindow>
#include <QTimer>
#include <memory>

class StartMain;

namespace Ui {
class CreatorWindow;
}

namespace Draw::Zones {
class LiveShell;
}

namespace Draw::Creator {

class CreatorInspector;
class CreatorTabs;
class EditOverlay;
class Segmented;
class Stage;

inline constexpr int kConfirmSeconds = 15;
inline constexpr int kMessageMs = 4000;

class CreatorWindow : public QMainWindow {
    Q_OBJECT

public:
    // `request`: a interface a editar, como em InstallInterface. Vazio ou sumida: a que está em uso.
    explicit CreatorWindow(const QString& request = {});
    ~CreatorWindow() override;

    [[nodiscard]] Model& Editing() noexcept { return model_; }
    [[nodiscard]] Draw::Zones::LiveShell& Shell() noexcept { return *shell_; }
    [[nodiscard]] EditOverlay& Overlay() noexcept;
    [[nodiscard]] StartMain& Program() noexcept { return *draw_; }

    void SetTesting(bool on);
    [[nodiscard]] bool IsTesting() const noexcept { return testing_; }
    void SetScreen(int index);
    bool SaveAs(const QString& name);
    // Se já houver outra salva com o mesmo nome, a que chega ganha um número: Salvar não apaga a da pessoa.
    void ImportFrom(const QString& path);
    // Passa a valer e pergunta se fica: sem resposta em 15 s, volta a de antes.
    void Use();
    void FinishUse(bool keep);
    [[nodiscard]] int SecondsLeft() const noexcept { return seconds_left_; }
    // Ctrl+Alt+Home: volta ao Clássico, esteja como estiver.
    void Rescue();
    // Há mudança que ainda não está em disco.
    [[nodiscard]] bool HasUnsavedWork() const;

signals:
    void used(const QString& request);   // passou a ser a interface do DRAW
    void saved(const QString& path);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void BuildBar();
    void BuildCenter();
    void BuildScreenPicker();
    void ConnectAll();
    void ShowSpec();
    void ShowTheme();
    void PlaceScreenPicker();
    void OpenSample();
    void Save();
    void Import();
    void Export();
    [[nodiscard]] bool KeepInUse();
    void AskDelete(const QString& name);
    void PickInterface(QWidget* anchor);

    std::unique_ptr<Ui::CreatorWindow> ui_;
    Model model_;
    StartMain* draw_ = nullptr;
    Draw::Zones::LiveShell* shell_ = nullptr;
    CreatorTabs* tabs_ = nullptr;
    CreatorInspector* inspector_ = nullptr;
    Stage* stage_ = nullptr;
    Segmented* screen_ = nullptr;
    QWidget* screen_box_ = nullptr;
    QTimer countdown_;
    int seconds_left_ = 0;
    bool testing_ = false;
    InterfaceSpec shown_;
    InterfaceSpec in_use_;
};

} // namespace Draw::Creator
