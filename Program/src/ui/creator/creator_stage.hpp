#pragma once

// O meio do Criador. Editando, mostra uma FOTO do DRAW inteiro, reduzida para caber: o programa de
// verdade está montado fora da vista, do tamanho da tela escolhida. Testando, ele vem para cá em pessoa.

#include <QPixmap>
#include <QTimer>
#include <QWidget>

class StartMain;

namespace Draw::Zones {
class LiveShell;
}

namespace Draw::Creator {

class EditOverlay;
class Model;

class Stage : public QWidget {
    Q_OBJECT

public:
    Stage(Model& model, StartMain& draw, Draw::Zones::LiveShell& shell, QWidget* parent);

    [[nodiscard]] EditOverlay& Overlay() noexcept { return *overlay_; }
    void SetScreen(const QSize& screen);
    void SetTesting(bool on);
    // Tira a foto de novo daqui a pouco (várias mudanças seguidas viram uma foto).
    void Refresh();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void Arrange();
    void TakePicture();
    void FitDrawing();

    StartMain& draw_;
    Draw::Zones::LiveShell& shell_;
    EditOverlay* overlay_ = nullptr;
    QSize screen_;
    QTimer picture_timer_;
    QTimer settle_timer_;
    bool testing_ = false;
};

} // namespace Draw::Creator
