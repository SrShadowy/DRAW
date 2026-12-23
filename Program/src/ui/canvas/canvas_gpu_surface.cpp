#include "canvas_gpu_surface.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_widget.hpp"

#include <QCoreApplication>
#include <QEvent>
#include <QTimer>

#if defined(DRAW_HAS_GL_SURFACE)
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLWidget>
#include <functional>
#include <utility>

namespace Draw {

namespace {

constexpr GLenum kTextureWidth = 0x1000;
constexpr GLenum kTextureHeight = 0x1001;

// Filha que só cobre o canvas: os eventos são dele.
void CoverOnly(QWidget& child) {
    child.setAttribute(Qt::WA_TransparentForMouseEvents, true);
    child.setFocusPolicy(Qt::NoFocus);
}

// Não desenha nada por si: quem escreve na textura é o contexto do DRAW. O Qt só a compõe.
class SurfaceWidget : public QOpenGLWidget {
public:
    SurfaceWidget(QWidget* parent, std::function<void()> recreated, std::function<void()> needs_content)
        : QOpenGLWidget(parent), recreated_(std::move(recreated)), needs_content_(std::move(needs_content)) {
        setUpdateBehavior(QOpenGLWidget::PartialUpdate);   // o Qt não pode apagar a textura entre quadros
        CoverOnly(*this);
        connect(this, &QOpenGLWidget::resized, this, [this] { recreated_(); });
    }

protected:
    void initializeGL() override { recreated_(); }   // também ao mudar de janela (canvas flutuante)
    void paintGL() override { needs_content_(); }

private:
    std::function<void()> recreated_;
    std::function<void()> needs_content_;
};

class OverlayWidget : public QWidget {
public:
    explicit OverlayWidget(CanvasWidget& canvas) : QWidget(&canvas), canvas_(canvas) {
        CoverOnly(*this);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

protected:
    void paintEvent(QPaintEvent* event) override { CanvasRenderHandler::Paint(canvas_, event, *this); }

private:
    CanvasWidget& canvas_;
};

} // namespace

bool CanvasGpuSurface::Available() {
    return QCoreApplication::testAttribute(Qt::AA_ShareOpenGLContexts) && QOpenGLContext::globalShareContext();
}

CanvasGpuSurface* CanvasGpuSurface::CreateFor(CanvasWidget& canvas) {
    return Available() ? new CanvasGpuSurface(canvas) : nullptr;
}

CanvasGpuSurface::CanvasGpuSurface(CanvasWidget& canvas) : QObject(&canvas), canvas_(canvas) {
    surface_ = new SurfaceWidget(
        &canvas, [this] { ForgetTarget(); },
        [this] {
            if (!has_content_) {
                // A textura acabou de nascer, depois da pintura do canvas: ele pinta de novo.
                QTimer::singleShot(0, &canvas_, [canvas = &canvas_] { canvas->update(); });
            }
        });
    overlay_ = new OverlayWidget(canvas);
    overlay_->setObjectName(QString::fromLatin1(kOverlayName));
    surface_->setGeometry(canvas.rect());
    overlay_->setGeometry(canvas.rect());
    canvas.installEventFilter(this);
}

bool CanvasGpuSurface::eventFilter(QObject* watched, QEvent* event) {
    if (watched == &canvas_ && event->type() == QEvent::Resize) {
        surface_->setGeometry(canvas_.rect());
        overlay_->setGeometry(canvas_.rect());
    }
    return QObject::eventFilter(watched, event);
}

void CanvasGpuSurface::ForgetTarget() noexcept {
    target_.reset();
    has_content_ = false;
}

std::optional<Gpu::SurfaceTarget> CanvasGpuSurface::Target() {
    if (target_) {
        return target_;
    }
    auto* widget = static_cast<QOpenGLWidget*>(surface_);
    if (!widget->isValid()) {
        return std::nullopt;
    }
    widget->makeCurrent();
    QOpenGLExtraFunctions* gl = widget->context()->extraFunctions();
    gl->glBindFramebuffer(GL_FRAMEBUFFER, widget->defaultFramebufferObject());
    GLint texture = 0;
    GLint width = 0;
    GLint height = 0;
    gl->glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                              GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &texture);
    gl->glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
    gl->glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, kTextureWidth, &width);
    gl->glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, kTextureHeight, &height);
    gl->glBindTexture(GL_TEXTURE_2D, 0);
    widget->doneCurrent();
    if (texture == 0 || width <= 0 || height <= 0) {
        return std::nullopt;
    }
    static uint64_t next_generation = 0;   // uma contagem para todas as janelas
    target_ = Gpu::SurfaceTarget{static_cast<uint32_t>(texture), QSize(width, height), ++next_generation};
    return target_;
}

QImage CanvasGpuSurface::GrabContent() const {
    return static_cast<QOpenGLWidget*>(surface_)->grabFramebuffer();
}

} // namespace Draw

#else // Qt sem o módulo de widgets de OpenGL: o canvas pinta sempre pelo caminho de sempre

namespace Draw {

bool CanvasGpuSurface::Available() { return false; }
CanvasGpuSurface* CanvasGpuSurface::CreateFor(CanvasWidget&) { return nullptr; }
CanvasGpuSurface::CanvasGpuSurface(CanvasWidget& canvas) : QObject(&canvas), canvas_(canvas) {}
bool CanvasGpuSurface::eventFilter(QObject* watched, QEvent* event) { return QObject::eventFilter(watched, event); }
void CanvasGpuSurface::ForgetTarget() noexcept {}
std::optional<Gpu::SurfaceTarget> CanvasGpuSurface::Target() { return std::nullopt; }
QImage CanvasGpuSurface::GrabContent() const { return {}; }

} // namespace Draw

#endif // DRAW_HAS_GL_SURFACE
