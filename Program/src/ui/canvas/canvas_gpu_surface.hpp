#pragma once

#include "../gpu/gpu_surface_target.hpp"
#include <QImage>
#include <QObject>
#include <optional>

class QWidget;

namespace Draw {

class CanvasWidget;

// F64b: o canvas como superfície da placa, sem trazer a vista de volta para a memória. São duas
// filhas do CanvasWidget, do tamanho dele e transparentes ao mouse e à caneta:
//   - embaixo, um widget de OpenGL cuja textura recebe o conteúdo do documento (papel + ladrilhos +
//     camada riscada), desenhado pelo contexto do DRAW (os dois contextos dividem texturas);
//   - em cima, um widget comum em que o paintEvent do canvas passa a acontecer: só as sobreposições
//     (seleção, anel do pincel, HUD...), com o QPainter de sempre. Quando a vista não pode ser da
//     placa (papel transparente, preto e branco, falta de memória), ele pinta tudo e cobre a outra.
//
// Só existe se a opção BETA já estava ligada quando o programa abriu (gpu_surface_setup.hpp): a
// divisão de texturas entre contextos tem de ser pedida antes do QApplication. Fora disso o
// CanvasWidget pinta como sempre, e nada aqui é criado.
class CanvasGpuSurface : public QObject {
public:
    static constexpr const char* kOverlayName = "CanvasOverlay";   // objectName da filha de cima

    [[nodiscard]] static bool Available();
    // A superfície do canvas, ou nullptr quando não está disponível. Filha de `canvas`.
    [[nodiscard]] static CanvasGpuSurface* CreateFor(CanvasWidget& canvas);

    // Onde desenhar agora; vazio enquanto a janela não foi mostrada ou se a placa recusou.
    [[nodiscard]] std::optional<Gpu::SurfaceTarget> Target();

    // A textura tem a vista inteira desenhada? Volta a false quando ela é recriada (tamanho, janela).
    [[nodiscard]] bool HasContent() const noexcept { return has_content_; }
    void SetHasContent(bool has_content) noexcept { has_content_ = has_content; }

    // O que está na superfície agora, sem as sobreposições (para teste).
    [[nodiscard]] QImage GrabContent() const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    explicit CanvasGpuSurface(CanvasWidget& canvas);
    void ForgetTarget() noexcept;

    CanvasWidget& canvas_;
    QWidget* surface_ = nullptr;
    QWidget* overlay_ = nullptr;
    std::optional<Gpu::SurfaceTarget> target_;
    bool has_content_ = false;
};

} // namespace Draw
