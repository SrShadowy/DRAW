#pragma once

#include <QWidget>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QStringList>

namespace Draw {

class QuickBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit QuickBarWidget(QWidget* parent = nullptr);
    ~QuickBarWidget() override = default;

    void SetZoom(float zoom);
    // Vista girada ou espelhada: "0°" e "Espelho" acendem, e clicar neles volta ao normal.
    void SetRotation(float deg);
    void SetFlipped(bool flipped);
    void SetStabilizerLevel(int level);
    void SetCanvasFloating(bool floating);

    // F9b: seletor de perfil de layout ("Layout" na QuickBar). A QuickBar so apresenta a lista e
    // emite o que o usuario pediu; quem mexe no WorkspaceProfileStore e a StartMain.
    void SetProfileNames(const QStringList& names, int active_index);

signals:
    void newRequested();
    void openRequested();
    void saveRequested();
    void undoRequested();
    void redoRequested();
    void zoomOutRequested();
    void zoomResetRequested();
    void zoomInRequested();
    void rotateCcwRequested();
    void rotateResetRequested();
    void rotateCwRequested();
    void flipToggled();
    void floatToggled();
    void stabilizerChanged(int level);
    // F9b: sinais do seletor de Layout.
    void profileSelected(int index);
    void saveProfileRequested();
    void manageProfilesRequested();

private:
    QLabel* zoom_label_ = nullptr;
    QLabel* rot_label_ = nullptr;
    QPushButton* btn_rot_reset_ = nullptr;
    QPushButton* btn_flip_ = nullptr;
    QPushButton* btn_float_ = nullptr;
    bool rotated_ = false;
    bool flipped_ = false;
    QComboBox* stabilizer_combo_ = nullptr;
    QComboBox* profile_combo_ = nullptr;
};

} // namespace Draw
