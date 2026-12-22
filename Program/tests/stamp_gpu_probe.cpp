// Sonda de medição (não é teste do CTest): um carimbo de pincel pelo motor de hoje contra um
// protótipo do mesmo carimbo pela placa de vídeo, na mesma folha e posição. Serve para decidir, com
// número, se vale levar o carimbo para a placa (F64d). O protótipo NÃO é o motor: usa a mesma
// fórmula de borda e de mistura do modo Cor em ponto flutuante de 32 bits e sem dither, e por isso a
// sonda também diz o quanto os pixels diferem. O "dedo" da placa é só uma carga parecida (ler a
// folha deslocada e misturar), para ter ordem de grandeza de tempo; os pixels dele não se comparam.
//
// Uso: stamp_gpu_probe   (precisa de OpenGL; a folha é 3840×2160, cerca de 100 MB de memória)
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_tile_stamper.hpp"
#include "../src/brush/smudge_source.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/tiles/tile.hpp"

#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheetW = 3840;
constexpr int kSheetH = 2160;
constexpr int kRepeats = 7;
constexpr double kHardness = 0.5;
constexpr double kDensity = 0.6;
constexpr int kStepBetweenRepeats = 37;   // cada repetição carimba um pouco ao lado
constexpr double kSmudgeMoveRatio = 0.05;   // cada passo do Dedo anda 5% do diâmetro
constexpr int kSmudgeSteps = 4;
constexpr double kStepMs = 16.0;
constexpr double kPigmentPaint = 0.3;
const Color32 kInk(230, 40, 40, 255);
constexpr double kBrushSizes[] = {200, 600, 2000, 5000};

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

Color32 SheetPixel(int x, int y) {
    return Color32(static_cast<uint8_t>(128 + 100 * std::sin(x / 37.0)),
                   static_cast<uint8_t>(128 + 100 * std::sin(y / 53.0)), static_cast<uint8_t>((x + y) / 16), 255);
}

void FillSheet(Canvas& canvas) {
    Layer* layer = canvas.ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            Color32* data = layer->Grid().GetOrCreateTile(tx, ty)->Data();
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    data[y * Tile::SIZE + x] = SheetPixel(tx * Tile::SIZE + x, ty * Tile::SIZE + y);
                }
            }
        }
    }
    layer->BumpRevision();
}

// A camada inteira numa imagem RGBA de 8 bits, linha a linha (ladrilho ausente = transparente).
std::vector<uint8_t> FlattenLayer(const Canvas& canvas) {
    std::vector<uint8_t> pixels(static_cast<size_t>(kSheetW) * kSheetH * 4, 0);
    const SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            const Tile* tile = grid.GetTile(tx, ty);
            if (!tile) {
                continue;
            }
            const int width = std::min<int>(Tile::SIZE, kSheetW - tx * Tile::SIZE);
            const int height = std::min<int>(Tile::SIZE, kSheetH - ty * Tile::SIZE);
            for (int y = 0; y < height; ++y) {
                const size_t at = (static_cast<size_t>(ty * Tile::SIZE + y) * kSheetW + tx * Tile::SIZE) * 4;
                std::memcpy(pixels.data() + at, tile->Data() + y * Tile::SIZE, static_cast<size_t>(width) * 4);
            }
        }
    }
    return pixels;
}

BrushParams ParamsFor(double size, BrushPaintMode mode) {
    BrushParams params;
    params.mode = mode;
    params.size = size;
    params.hardness = kHardness;
    params.density = kDensity;
    return params;
}

Vec2 StampCenter(int repeat) {
    return Vec2(kSheetW / 2 + repeat * kStepBetweenRepeats, kSheetH / 2 + repeat * kStepBetweenRepeats);
}

// Um carimbo do modo Cor pelo motor: BeginStroke carimba uma vez.
double MeasureEngineColor(Canvas& canvas, double size) {
    std::vector<double> samples;
    for (int i = 0; i < kRepeats; ++i) {
        BrushEngine engine;
        engine.SetStabilizerLevel(0);
        engine.SetParams(ParamsFor(size, BrushPaintMode::Color));
        engine.SetActiveColor(kInk);
        const StrokePoint point(StampCenter(i), 1.0, 0.0, 0.0, 0.0);
        const auto t0 = Clock::now();
        engine.BeginStroke(canvas, point);
        samples.push_back(Ms(t0, Clock::now()));
        engine.EndStroke(canvas);
    }
    return Median(samples);
}

// Um passo do Dedo pelo motor: o primeiro ponto carrega a tinta e os seguintes arrastam. Só entram
// na conta os passos em que o motor carimbou de fato (os outros ficam abaixo do espaçamento).
double MeasureEngineSmudge(Canvas& canvas, double size, ColorMixMode mix_mode) {
    std::vector<double> samples;
    for (int i = 0; i < kRepeats; ++i) {
        BrushEngine engine;
        engine.SetStabilizerLevel(0);
        BrushParams params = ParamsFor(size, BrushPaintMode::Smudge);
        params.mix_mode = mix_mode;
        params.smudge_paint = mix_mode == ColorMixMode::Pigment ? kPigmentPaint : 0.0;
        engine.SetParams(params);
        engine.SetActiveColor(kInk);
        const Vec2 center = StampCenter(i);
        engine.BeginStroke(canvas, StrokePoint(center, 1.0, 0.0, 0.0, 0.0));
        for (int step = 1; step <= kSmudgeSteps; ++step) {
            const StrokePoint moved(Vec2(center.x + step * size * kSmudgeMoveRatio, center.y), 1.0, 0.0, 0.0,
                                    step * kStepMs);
            const auto t0 = Clock::now();
            engine.UpdateStroke(canvas, moved);
            const double ms = Ms(t0, Clock::now());
            if (!engine.LastDirtyTiles().empty()) {
                samples.push_back(ms);
            }
        }
        engine.EndStroke(canvas);
    }
    return samples.empty() ? -1.0 : Median(samples);
}

const char* const kVertexShader =
    "#version 330 core\n"
    "layout(location = 0) in vec2 corner;\n"
    "uniform vec4 box;\n"      // x0, y0, x1, y1 em pixels da folha
    "uniform vec2 sheet;\n"
    "out vec2 pixel;\n"
    "void main() {\n"
    "    pixel = mix(box.xy, box.zw, corner);\n"
    "    gl_Position = vec4(pixel / sheet * 2 - 1, 0, 1);\n"
    "}\n";

// Modo Cor em destino opaco: a mesma borda do motor (r_outer = raio + 0,5; faixa = 0,5 + raio·(1 −
// dureza)) e cada canal anda src_a em direção à tinta. A mistura fica com o glBlendFunc.
const char* const kColorShader =
    "#version 330 core\n"
    "uniform vec2 center;\n"
    "uniform float r_outer;\n"
    "uniform float fade;\n"
    "uniform float density;\n"
    "uniform vec3 ink;\n"
    "in vec2 pixel;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    float falloff = clamp((r_outer - distance(pixel, center)) / fade, 0, 1);\n"
    "    color = vec4(ink, falloff * density);\n"
    "}\n";

// Carga parecida com a do Dedo: lê a cópia da folha deslocada e mistura pela mesma borda.
const char* const kSmudgeShader =
    "#version 330 core\n"
    "uniform sampler2D source;\n"
    "uniform vec2 sheet;\n"
    "uniform vec2 center;\n"
    "uniform vec2 move;\n"
    "uniform float r_outer;\n"
    "uniform float fade;\n"
    "uniform float density;\n"
    "in vec2 pixel;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    float falloff = clamp((r_outer - distance(pixel, center)) / fade, 0, 1);\n"
    "    color = vec4(texture(source, (pixel - move) / sheet).rgb, falloff * density);\n"
    "}\n";

struct Box {
    int x0, y0, x1, y1;   // x1/y1 exclusivos, já dentro da folha
    [[nodiscard]] int Width() const { return x1 - x0; }
    [[nodiscard]] int Height() const { return y1 - y0; }
};

class GpuStamper {
public:
    bool Init(const std::vector<uint8_t>& sheet_pixels) {
        QSurfaceFormat format;
        format.setRenderableType(QSurfaceFormat::OpenGL);
        format.setVersion(3, 3);
        format.setProfile(QSurfaceFormat::CoreProfile);
        context_.setFormat(format);
        surface_.setFormat(format);
        surface_.create();
        if (!context_.create() || !context_.makeCurrent(&surface_)) {
            return false;
        }
        gl_ = context_.extraFunctions();
        color_program_ = Build(kColorShader);
        smudge_program_ = Build(kSmudgeShader);
        if (color_program_ == 0 || smudge_program_ == 0) {
            return false;
        }
        static const float kCorners[] = {0, 0, 1, 0, 0, 1, 1, 1};
        GLuint vertex_array = 0;
        GLuint buffer = 0;
        gl_->glGenVertexArrays(1, &vertex_array);
        gl_->glBindVertexArray(vertex_array);
        gl_->glGenBuffers(1, &buffer);
        gl_->glBindBuffer(GL_ARRAY_BUFFER, buffer);
        gl_->glBufferData(GL_ARRAY_BUFFER, sizeof(kCorners), kCorners, GL_STATIC_DRAW);
        gl_->glEnableVertexAttribArray(0);
        gl_->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

        layer_ = MakeTexture(sheet_pixels.data());
        scratch_ = MakeTexture(nullptr);
        gl_->glGenFramebuffers(1, &layer_target_);
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_);
        gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, layer_, 0);
        gl_->glGenFramebuffers(1, &scratch_target_);
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, scratch_target_);
        gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scratch_, 0);
        gl_->glViewport(0, 0, kSheetW, kSheetH);
        gl_->glEnable(GL_BLEND);
        // Cor anda src_a em direção à tinta; o alfa do destino (opaco) fica como está.
        gl_->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        gl_->glPixelStorei(GL_PACK_ALIGNMENT, 4);
        return true;
    }

    const char* RendererName() { return reinterpret_cast<const char*>(gl_->glGetString(GL_RENDERER)); }

    void ResetLayer(const std::vector<uint8_t>& sheet_pixels) {
        gl_->glBindTexture(GL_TEXTURE_2D, layer_);
        gl_->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kSheetW, kSheetH, GL_RGBA, GL_UNSIGNED_BYTE, sheet_pixels.data());
        gl_->glFinish();
    }

    static Box BoxFor(Vec2 center, double size) {
        const double reach = size / 2 + 1;
        return Box{std::max(0, static_cast<int>(std::floor(center.x - reach))),
                   std::max(0, static_cast<int>(std::floor(center.y - reach))),
                   std::min(kSheetW, static_cast<int>(std::ceil(center.x + reach))),
                   std::min(kSheetH, static_cast<int>(std::ceil(center.y + reach)))};
    }

    void StampColor(Vec2 center, double size) {
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_);
        gl_->glUseProgram(color_program_);
        SetShape(color_program_, center, size);
        gl_->glUniform3f(gl_->glGetUniformLocation(color_program_, "ink"), kInk.r / 255.f, kInk.g / 255.f,
                         kInk.b / 255.f);
        gl_->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void StampSmudge(Vec2 center, double size) {
        const Box box = BoxFor(center, size);
        gl_->glBindFramebuffer(GL_READ_FRAMEBUFFER, layer_target_);
        gl_->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scratch_target_);
        gl_->glBlitFramebuffer(box.x0, box.y0, box.x1, box.y1, box.x0, box.y0, box.x1, box.y1, GL_COLOR_BUFFER_BIT,
                               GL_NEAREST);
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_);
        gl_->glUseProgram(smudge_program_);
        SetShape(smudge_program_, center, size);
        gl_->glUniform2f(gl_->glGetUniformLocation(smudge_program_, "move"),
                         static_cast<float>(size * kSmudgeMoveRatio), 0);
        gl_->glBindTexture(GL_TEXTURE_2D, scratch_);
        gl_->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    void Finish() { gl_->glFinish(); }

    [[nodiscard]] QOpenGLExtraFunctions* Gl() { return gl_; }
    [[nodiscard]] GLuint LayerTexture() const { return layer_; }
    [[nodiscard]] GLuint LayerTarget() const { return layer_target_; }
    [[nodiscard]] GLuint BuildProgram(const char* vertex_source, const char* fragment_source) {
        return Build(vertex_source, fragment_source);
    }
    // O Dedo de verdade troca mistura e visor; isto devolve o estado dos carimbos simples.
    void RestoreStampState() {
        gl_->glViewport(0, 0, kSheetW, kSheetH);
        gl_->glEnable(GL_BLEND);
        gl_->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    }

    // Traz de volta para a memória só a caixa do carimbo (o que o motor precisaria para continuar
    // dono do documento).
    void ReadBox(const Box& box, std::vector<uint8_t>& out) {
        out.resize(static_cast<size_t>(box.Width()) * box.Height() * 4);
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_);
        gl_->glReadPixels(box.x0, box.y0, box.Width(), box.Height(), GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    }

private:
    GLuint MakeTexture(const uint8_t* pixels) {
        GLuint texture = 0;
        gl_->glGenTextures(1, &texture);
        gl_->glBindTexture(GL_TEXTURE_2D, texture);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSheetW, kSheetH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        return texture;
    }

    GLuint Compile(GLenum type, const char* source) {
        const GLuint shader = gl_->glCreateShader(type);
        gl_->glShaderSource(shader, 1, &source, nullptr);
        gl_->glCompileShader(shader);
        GLint ok = GL_FALSE;
        gl_->glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok != GL_TRUE) {
            char log[512] = {};
            gl_->glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::printf("shader: %s\n", log);
            return 0;
        }
        return shader;
    }

    GLuint Build(const char* fragment_source) { return Build(kVertexShader, fragment_source); }

    GLuint Build(const char* vertex_source, const char* fragment_source) {
        const GLuint vertex = Compile(GL_VERTEX_SHADER, vertex_source);
        const GLuint fragment = Compile(GL_FRAGMENT_SHADER, fragment_source);
        if (vertex == 0 || fragment == 0) {
            return 0;
        }
        const GLuint program = gl_->glCreateProgram();
        gl_->glAttachShader(program, vertex);
        gl_->glAttachShader(program, fragment);
        gl_->glLinkProgram(program);
        GLint ok = GL_FALSE;
        gl_->glGetProgramiv(program, GL_LINK_STATUS, &ok);
        return ok == GL_TRUE ? program : 0;
    }

    void SetShape(GLuint program, Vec2 center, double size) {
        const double radius = size / 2;
        const double fade = 0.5 + radius * (1.0 - kHardness);
        const Box box = BoxFor(center, size);
        gl_->glUniform4f(gl_->glGetUniformLocation(program, "box"), static_cast<float>(box.x0),
                         static_cast<float>(box.y0), static_cast<float>(box.x1), static_cast<float>(box.y1));
        gl_->glUniform2f(gl_->glGetUniformLocation(program, "sheet"), kSheetW, kSheetH);
        // O centro do pixel (x, y) da folha fica em (x + 0,5, y + 0,5) no fragmento; o motor mede a
        // distância a partir do centro do pixel, então o centro do carimbo anda meio pixel junto.
        gl_->glUniform2f(gl_->glGetUniformLocation(program, "center"), static_cast<float>(center.x + 0.5),
                         static_cast<float>(center.y + 0.5));
        gl_->glUniform1f(gl_->glGetUniformLocation(program, "r_outer"), static_cast<float>(radius + 0.5));
        gl_->glUniform1f(gl_->glGetUniformLocation(program, "fade"), static_cast<float>(fade));
        gl_->glUniform1f(gl_->glGetUniformLocation(program, "density"), static_cast<float>(kDensity));
    }

    QOffscreenSurface surface_;
    QOpenGLContext context_;
    QOpenGLExtraFunctions* gl_ = nullptr;
    GLuint color_program_ = 0;
    GLuint smudge_program_ = 0;
    GLuint layer_ = 0;
    GLuint scratch_ = 0;
    GLuint layer_target_ = 0;
    GLuint scratch_target_ = 0;
};

// ---------------------------------------------------------------------------------------------
// O Dedo de verdade (modo regular, sem tinta própria), o mesmo algoritmo do motor:
//   1. o patch (tinta pré-multiplicada, em ponto flutuante) acompanha o carimbo e absorve o que
//      está debaixo dele ANTES de pintar: acc = keep·acc + (1 − keep)·folha;
//   2. o carimbo deposita o patch na folha com taxa = densidade × borda, em pré-multiplicado.
// Acima de kSmudgePatchMaxCells por lado, cada célula do patch é a média de um bloco step×step e o
// depósito lê o patch com filtro bilinear, igual ao motor. Diferenças: sem dither, e a folha mora
// na placa em pré-multiplicado de 8 bits (igual ao motor só quando a folha é opaca, como aqui).
constexpr GLenum kGlSrc1Color = 0x88F9;
constexpr GLenum kGlOneMinusSrc1Color = 0x88FA;
constexpr double kSmudgeSpacing = 0.025;   // um carimbo por passo: o teto do sub-passo do motor
constexpr int kSmudgeDabs = 12;

const char* const kPatchVertexShader =
    "#version 330 core\n"
    "layout(location = 0) in vec2 corner;\n"
    "void main() { gl_Position = vec4(corner * 2 - 1, 0, 1); }\n";

// Uma célula do patch: média do bloco step×step da folha (borda repetida fora dela), misturada
// com o que a mesma célula já carregava.
const char* const kPatchUpdateShader =
    "#version 330 core\n"
    "uniform sampler2D layer;\n"
    "uniform sampler2D previous;\n"
    "uniform ivec2 patch_origin;\n"
    "uniform int step_px;\n"
    "uniform float keep;\n"
    "out vec4 ink;\n"
    "void main() {\n"
    "    ivec2 cell = ivec2(gl_FragCoord.xy);\n"
    "    ivec2 limit = textureSize(layer, 0) - 1;\n"
    "    vec4 sum = vec4(0);\n"
    "    for (int r = 0; r < step_px; ++r) {\n"
    "        for (int c = 0; c < step_px; ++c) {\n"
    "            ivec2 at = clamp(patch_origin + cell * step_px + ivec2(c, r), ivec2(0), limit);\n"
    "            sum += texelFetch(layer, at, 0);\n"
    "        }\n"
    "    }\n"
    "    vec4 under = sum * 255 / float(step_px * step_px);\n"
    "    ink = texelFetch(previous, cell, 0) * keep + under * (1 - keep);\n"
    "}\n";

// Depósito: folha = folha·(1 − taxa) + tinta·taxa, pelos dois valores de saída (mistura de duas
// fontes). Fora do círculo e com taxa desprezível o pixel não é tocado, como no motor.
const char* const kPatchDepositShader =
    "#version 330 core\n"
    "uniform sampler2D patch_ink;\n"
    "uniform vec2 patch_origin_px;\n"
    "uniform float patch_side_px;\n"
    "uniform vec2 center;\n"
    "uniform float r_outer;\n"
    "uniform float fade;\n"
    "uniform float density;\n"
    "in vec2 pixel;\n"
    "layout(location = 0, index = 0) out vec4 color;\n"
    "layout(location = 0, index = 1) out vec4 factor;\n"
    "void main() {\n"
    "    float dist = distance(pixel, center);\n"
    "    float rate = density * clamp((r_outer - dist) / fade, 0, 1);\n"
    "    if (dist > r_outer || rate <= 0.001) discard;\n"
    "    vec4 ink = texture(patch_ink, (pixel - patch_origin_px) / patch_side_px) / 255;\n"
    "    color = ink * rate;\n"
    "    factor = vec4(rate);\n"
    "}\n";

class GpuSmudge {
public:
    bool Init(GpuStamper& host, double size) {
        gl_ = host.Gl();
        layer_ = host.LayerTexture();
        layer_target_ = host.LayerTarget();
        update_program_ = host.BuildProgram(kPatchVertexShader, kPatchUpdateShader);
        deposit_program_ = host.BuildProgram(kVertexShader, kPatchDepositShader);
        if (update_program_ == 0 || deposit_program_ == 0) {
            return false;
        }
        size_ = size;
        const int extent = static_cast<int>(std::ceil(2 * (size / 2 + 0.5))) + kSmudgePatchMarginPx;
        const SmudgePatchGrid grid = SmudgePatchGrid::ForExtent(extent);
        step_ = grid.step;
        cells_ = grid.cells;
        for (int i = 0; i < 2; ++i) {
            gl_->glGenTextures(1, &patch_[i]);
            gl_->glBindTexture(GL_TEXTURE_2D, patch_[i]);
            gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, cells_, cells_, 0, GL_RGBA, GL_FLOAT, nullptr);
            gl_->glGenFramebuffers(1, &patch_target_[i]);
            gl_->glBindFramebuffer(GL_FRAMEBUFFER, patch_target_[i]);
            gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, patch_[i], 0);
            if (gl_->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                return false;
            }
        }
        return true;
    }

    void Release() {
        gl_->glDeleteTextures(2, patch_);
        gl_->glDeleteFramebuffers(2, patch_target_);
    }

    [[nodiscard]] int Step() const { return step_; }
    [[nodiscard]] int Cells() const { return cells_; }

    // Um carimbo do Dedo em `pos`; `first` = o patch ainda não carrega nada.
    void Stamp(Vec2 pos, bool first, double dab_alpha) {
        const int side = step_ * cells_;
        const int x0 = static_cast<int>(std::floor(pos.x)) - side / 2;
        const int y0 = static_cast<int>(std::floor(pos.y)) - side / 2;
        const int next = 1 - current_;

        gl_->glDisable(GL_BLEND);
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, patch_target_[next]);
        gl_->glViewport(0, 0, cells_, cells_);
        gl_->glUseProgram(update_program_);
        gl_->glActiveTexture(GL_TEXTURE1);
        gl_->glBindTexture(GL_TEXTURE_2D, patch_[current_]);
        gl_->glActiveTexture(GL_TEXTURE0);
        gl_->glBindTexture(GL_TEXTURE_2D, layer_);
        gl_->glUniform1i(gl_->glGetUniformLocation(update_program_, "layer"), 0);
        gl_->glUniform1i(gl_->glGetUniformLocation(update_program_, "previous"), 1);
        gl_->glUniform2i(gl_->glGetUniformLocation(update_program_, "patch_origin"), x0, y0);
        gl_->glUniform1i(gl_->glGetUniformLocation(update_program_, "step_px"), step_);
        gl_->glUniform1f(gl_->glGetUniformLocation(update_program_, "keep"),
                         first ? 0 : static_cast<float>(BrushParams{}.persistence));
        gl_->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        current_ = next;

        const double radius = size_ / 2;
        const Box box = GpuStamper::BoxFor(pos, size_);
        gl_->glEnable(GL_BLEND);
        gl_->glBlendFunc(GL_ONE, kGlOneMinusSrc1Color);
        gl_->glBindFramebuffer(GL_FRAMEBUFFER, layer_target_);
        gl_->glViewport(0, 0, kSheetW, kSheetH);
        gl_->glUseProgram(deposit_program_);
        gl_->glBindTexture(GL_TEXTURE_2D, patch_[current_]);
        gl_->glUniform1i(gl_->glGetUniformLocation(deposit_program_, "patch_ink"), 0);
        gl_->glUniform4f(gl_->glGetUniformLocation(deposit_program_, "box"), static_cast<float>(box.x0),
                         static_cast<float>(box.y0), static_cast<float>(box.x1), static_cast<float>(box.y1));
        gl_->glUniform2f(gl_->glGetUniformLocation(deposit_program_, "sheet"), kSheetW, kSheetH);
        gl_->glUniform2f(gl_->glGetUniformLocation(deposit_program_, "patch_origin_px"), static_cast<float>(x0),
                         static_cast<float>(y0));
        gl_->glUniform1f(gl_->glGetUniformLocation(deposit_program_, "patch_side_px"), static_cast<float>(side));
        // O motor mede a distância do centro do pixel (x + 0,5) até o ponto do carimbo, que é
        // exatamente a coordenada do fragmento: o centro entra sem deslocamento.
        gl_->glUniform2f(gl_->glGetUniformLocation(deposit_program_, "center"), static_cast<float>(pos.x),
                         static_cast<float>(pos.y));
        gl_->glUniform1f(gl_->glGetUniformLocation(deposit_program_, "r_outer"), static_cast<float>(radius + 0.5));
        gl_->glUniform1f(gl_->glGetUniformLocation(deposit_program_, "fade"),
                         static_cast<float>(0.5 + radius * (1.0 - kHardness)));
        gl_->glUniform1f(gl_->glGetUniformLocation(deposit_program_, "density"), static_cast<float>(dab_alpha));
        gl_->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

private:
    QOpenGLExtraFunctions* gl_ = nullptr;
    GLuint layer_ = 0;
    GLuint layer_target_ = 0;
    GLuint update_program_ = 0;
    GLuint deposit_program_ = 0;
    GLuint patch_[2] = {0, 0};
    GLuint patch_target_[2] = {0, 0};
    int current_ = 0;
    int step_ = 1;
    int cells_ = 1;
    double size_ = 0;
};

// Ponto do carimbo `n` de um arrasto reto do Dedo, um sub-passo do motor por carimbo. As frações
// (0,25) mantêm o piso da posição longe de uma virada por erro de arredondamento.
Vec2 SmudgeDabPos(double size, int n) {
    const double step = size * kSmudgeSpacing;
    return Vec2(kSheetW / 2 - step * kSmudgeDabs / 2 + n * step + 0.25, kSheetH / 2 + 0.25);
}

// Taxa de depósito do Dedo num carimbo que andou `step` pixels: o motor normaliza por distância.
double SmudgeDabAlpha(double size, double step, bool first) {
    const double fraction = first ? 1.0 : step / std::max(kSmudgeMaxStepPx, size * kSmudgeReferenceStep);
    return 1.0 - std::pow(1.0 - kDensity, fraction);
}

// Um carimbo do Dedo com as peças do próprio motor (SmudgeAccumulator + BrushTileStamper), no ponto
// que a sonda escolhe: mesma absorção, mesma borda, mesma conta por pixel e mesmo dither do motor.
// O BrushEngine fica de fora só porque decide sozinho onde cai cada carimbo (interpolação).
void EngineSmudgeDab(Canvas& canvas, const BrushParams& params, SmudgeAccumulator& accum, Vec2 pos,
                     uint32_t dab_index, double dab_alpha) {
    SparseGrid& grid = canvas.ActiveLayer()->Grid();
    const double radius = params.size / 2;
    const double r_outer = radius + 0.5;
    const int extent = static_cast<int>(std::ceil(2 * r_outer)) + kSmudgePatchMarginPx;
    accum.Update(grid, pos, extent, kSheetW, kSheetH, params.persistence);

    DabContext ctx;
    ctx.pos = pos;
    ctx.radius = radius;
    ctx.r_outer = r_outer;
    ctx.r_outer2 = r_outer * r_outer;
    ctx.fade_range = 0.5 + radius * (1.0 - params.hardness);
    const double r_inner = std::max(0.0, r_outer - ctx.fade_range);
    ctx.r_inner2 = r_inner * r_inner;
    ctx.dab_alpha = dab_alpha;
    ctx.inv_radius = 1.0 / radius;
    ctx.dab_index = dab_index;
    ctx.selection = &canvas.GetSelection();
    ctx.params = &params;
    ctx.grid = &grid;
    ctx.canvas_width = kSheetW;
    ctx.canvas_height = kSheetH;
    ctx.smudge_accum = &accum;

    const int x0 = std::max(0, static_cast<int>(std::floor(pos.x - r_outer)));
    const int x1 = std::min(kSheetW - 1, static_cast<int>(std::ceil(pos.x + r_outer)));
    const int y0 = std::max(0, static_cast<int>(std::floor(pos.y - r_outer)));
    const int y1 = std::min(kSheetH - 1, static_cast<int>(std::ceil(pos.y + r_outer)));
    std::vector<TileWorkItem> work;
    for (int ty = y0 / Tile::SIZE; ty <= y1 / Tile::SIZE; ++ty) {
        for (int tx = x0 / Tile::SIZE; tx <= x1 / Tile::SIZE; ++tx) {
            TileWorkItem item;
            item.tile = grid.GetOrCreateTile(tx, ty);
            item.tx = tx;
            item.ty = ty;
            item.tile_left = tx * Tile::SIZE;
            item.tile_top = ty * Tile::SIZE;
            item.start_x = std::max(x0, item.tile_left);
            item.end_x = std::min(x1, item.tile_left + Tile::SIZE - 1);
            item.start_y = std::max(y0, item.tile_top);
            item.end_y = std::min(y1, item.tile_top + Tile::SIZE - 1);
            work.push_back(item);
        }
    }
    BrushTileStamper::StampBatch(ctx, work);
}

// O mesmo arrasto pelos dois caminhos, em folhas limpas: tempo por carimbo e diferença de pixels.
void RunRealSmudge(GpuStamper& gpu, const std::vector<uint8_t>& sheet_pixels, double size) {
    Canvas canvas(kSheetW, kSheetH, 300.0);
    FillSheet(canvas);
    const BrushParams params = ParamsFor(size, BrushPaintMode::Smudge);
    const double step = size * kSmudgeSpacing;
    SmudgeAccumulator accum;
    std::vector<double> engine_samples;
    EngineSmudgeDab(canvas, params, accum, SmudgeDabPos(size, 0), 0, SmudgeDabAlpha(size, step, true));
    for (int n = 1; n <= kSmudgeDabs; ++n) {
        const auto t0 = Clock::now();
        EngineSmudgeDab(canvas, params, accum, SmudgeDabPos(size, n), static_cast<uint32_t>(n),
                        SmudgeDabAlpha(size, step, false));
        engine_samples.push_back(Ms(t0, Clock::now()));
    }
    const std::vector<uint8_t> by_engine = FlattenLayer(canvas);

    gpu.ResetLayer(sheet_pixels);
    GpuSmudge smudge;
    if (!smudge.Init(gpu, size)) {
        std::printf("  %4.0f px: a placa recusou o patch do Dedo\n", size);
        return;
    }
    std::vector<double> gpu_samples;
    smudge.Stamp(SmudgeDabPos(size, 0), true, SmudgeDabAlpha(size, step, true));
    gpu.Finish();
    for (int n = 1; n <= kSmudgeDabs; ++n) {
        const auto t0 = Clock::now();
        smudge.Stamp(SmudgeDabPos(size, n), false, SmudgeDabAlpha(size, step, false));
        gpu.Finish();
        gpu_samples.push_back(Ms(t0, Clock::now()));
    }
    std::vector<uint8_t> by_gpu;
    const auto read0 = Clock::now();
    gpu.ReadBox(Box{0, 0, kSheetW, kSheetH}, by_gpu);
    const double read_ms = Ms(read0, Clock::now());
    smudge.Release();
    gpu.RestoreStampState();

    int max_diff = 0;
    long long changed = 0;
    long long different = 0;
    long long over_two = 0;
    long long total_diff = 0;
    for (size_t i = 0; i < by_engine.size(); i += 4) {
        const bool touched = std::memcmp(&by_engine[i], &sheet_pixels[i], 4) != 0 ||
                             std::memcmp(&by_gpu[i], &sheet_pixels[i], 4) != 0;
        if (!touched) {
            continue;
        }
        ++changed;
        int pixel_diff = 0;
        for (int c = 0; c < 4; ++c) {
            pixel_diff = std::max(pixel_diff, std::abs(by_engine[i + c] - by_gpu[i + c]));
        }
        max_diff = std::max(max_diff, pixel_diff);
        different += pixel_diff != 0 ? 1 : 0;
        over_two += pixel_diff > 2 ? 1 : 0;
        total_diff += pixel_diff;
    }
    std::printf("  %4.0f px (patch %d x %d, bloco %d): motor %.2f ms por carimbo, placa %.2f ms; "
                "ler a folha inteira no fim %.1f ms\n",
                size, smudge.Cells(), smudge.Cells(), smudge.Step(), Median(engine_samples), Median(gpu_samples),
                read_ms);
    std::printf("           pixels: %lld tocados, %.1f%% diferentes, %.2f%% com mais de 2 niveis, maxima %d, "
                "media %.3f\n",
                changed, changed ? 100.0 * different / changed : 0.0, changed ? 100.0 * over_two / changed : 0.0,
                max_diff, changed ? static_cast<double>(total_diff) / changed : 0.0);
}


struct Timing {
    double stamp_ms = 0;
    double stamp_and_read_ms = 0;
};

template <typename StampFn>
Timing MeasureGpu(GpuStamper& gpu, double size, StampFn stamp) {
    std::vector<double> stamp_samples;
    std::vector<double> read_samples;
    std::vector<uint8_t> box_pixels;
    for (int i = 0; i < kRepeats; ++i) {
        const Vec2 center = StampCenter(i);
        gpu.Finish();
        const auto t0 = Clock::now();
        stamp(center, size);
        gpu.Finish();
        const auto t1 = Clock::now();
        gpu.ReadBox(GpuStamper::BoxFor(center, size), box_pixels);
        stamp_samples.push_back(Ms(t0, t1));
        read_samples.push_back(Ms(t0, Clock::now()));
    }
    return Timing{Median(stamp_samples), Median(read_samples)};
}

// Um carimbo do modo Cor no mesmo lugar pelos dois caminhos, em folhas limpas: quanto os pixels diferem.
void ComparePixels(GpuStamper& gpu, const std::vector<uint8_t>& sheet_pixels, double size) {
    Canvas canvas(kSheetW, kSheetH, 300.0);
    FillSheet(canvas);
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(ParamsFor(size, BrushPaintMode::Color));
    engine.SetActiveColor(kInk);
    const Vec2 center = StampCenter(0);
    engine.BeginStroke(canvas, StrokePoint(center, 1.0, 0.0, 0.0, 0.0));
    engine.EndStroke(canvas);
    const std::vector<uint8_t> by_engine = FlattenLayer(canvas);

    gpu.ResetLayer(sheet_pixels);
    gpu.StampColor(center, size);
    std::vector<uint8_t> by_gpu;
    gpu.ReadBox(Box{0, 0, kSheetW, kSheetH}, by_gpu);

    int max_diff = 0;
    long long changed = 0;
    long long different = 0;
    long long total_diff = 0;
    for (size_t i = 0; i < by_engine.size(); i += 4) {
        const bool touched = std::memcmp(&by_engine[i], &sheet_pixels[i], 4) != 0 ||
                             std::memcmp(&by_gpu[i], &sheet_pixels[i], 4) != 0;
        if (!touched) {
            continue;
        }
        ++changed;
        int pixel_diff = 0;
        for (int c = 0; c < 4; ++c) {
            pixel_diff = std::max(pixel_diff, std::abs(by_engine[i + c] - by_gpu[i + c]));
        }
        max_diff = std::max(max_diff, pixel_diff);
        different += pixel_diff != 0 ? 1 : 0;
        total_diff += pixel_diff;
    }
    std::printf("  %4.0f px: %lld pixels tocados, %.1f%% diferentes, diferenca maxima %d niveis, media %.3f\n", size,
                changed, changed ? 100.0 * different / changed : 0.0, max_diff,
                changed ? static_cast<double>(total_diff) / changed : 0.0);
}

} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc > 1 && std::strcmp(argv[1], "--smoke") == 0) {
        const std::vector<uint8_t> blank(static_cast<size_t>(kSheetW) * kSheetH * 4, 0);
        GpuStamper gpu;
        const bool has_gpu = gpu.Init(blank);
        std::printf("stamp_gpu_probe smoke: placa %s\n", has_gpu ? gpu.RendererName() : "indisponivel");
        return 0;
    }
    Canvas canvas(kSheetW, kSheetH, 300.0);
    FillSheet(canvas);
    const std::vector<uint8_t> sheet_pixels = FlattenLayer(canvas);

    GpuStamper gpu;
    const bool has_gpu = gpu.Init(sheet_pixels);
    if (has_gpu) {
        std::printf("placa: %s\n", gpu.RendererName());
    } else {
        std::printf("sem OpenGL nesta plataforma: so o motor\n");
    }

    std::printf("motor: Cor = ms por carimbo; Dedo = ms por evento da caneta que anda 5%% do diametro (pode\n"
                "ter mais de um carimbo). placa: ms por carimbo; o Dedo dela e so uma carga parecida.\n");
    std::printf("%-8s | %8s %8s %8s | %9s %9s | %9s %9s\n", "pincel", "Cor", "Dedo", "Dedo pig", "placa Cor",
                "+ ler", "placa Dedo", "+ ler");
    for (double size : kBrushSizes) {
        const double engine_color = MeasureEngineColor(canvas, size);
        const double engine_smudge = MeasureEngineSmudge(canvas, size, ColorMixMode::Regular);
        const double engine_pigment = MeasureEngineSmudge(canvas, size, ColorMixMode::Pigment);
        if (!has_gpu) {
            std::printf("%5.0f px | %8.2f %8.2f %8.2f |\n", size, engine_color, engine_smudge, engine_pigment);
            continue;
        }
        const Timing color = MeasureGpu(gpu, size, [&](Vec2 c, double s) { gpu.StampColor(c, s); });
        const Timing smudge = MeasureGpu(gpu, size, [&](Vec2 c, double s) { gpu.StampSmudge(c, s); });
        std::printf("%5.0f px | %8.2f %8.2f %8.2f | %9.2f %9.2f | %9.2f %9.2f\n", size, engine_color, engine_smudge,
                    engine_pigment, color.stamp_ms, color.stamp_and_read_ms, smudge.stamp_ms,
                    smudge.stamp_and_read_ms);
    }

    if (has_gpu) {
        std::printf("pixels do modo Cor, motor contra placa (um carimbo em folha limpa):\n");
        for (double size : kBrushSizes) {
            ComparePixels(gpu, sheet_pixels, size);
        }
    }
    if (has_gpu) {
        std::printf("Dedo de verdade (regular, sem tinta propria), %d carimbos seguidos, motor contra placa:\n",
                    kSmudgeDabs);
        for (double size : kBrushSizes) {
            RunRealSmudge(gpu, sheet_pixels, size);
        }
    }
    return 0;
}
