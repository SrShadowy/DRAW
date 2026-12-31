#pragma once

// Ícones vetoriais das ferramentas, desenhados numa grade 24×24.
//
// Cada constante guarda só o CORPO do SVG; `RenderToolSvg` embrulha com o <svg> padrão
// (traço de 1.6, pontas arredondadas, cor de tinta). Cores usadas nos corpos:
//   tinta   #D5DBE8 (herdada do <svg>)      destaque #38BDF8
//   fundo   #1B1F2A (preenchimento de nós)  quente   #F59E0B
//   rosa    #F472B6                         alerta   #F87171
//
// Embutidos como texto (e não como .qrc) para os executáveis de teste, que compilam as fontes
// de UI à mão, enxergarem os mesmos ícones sem plumbing extra de recursos.

#include "../theme/live_theme.hpp"
#include <QByteArray>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace Draw::ToolSvg {

// ---- Navegação / seleção -------------------------------------------------------------------

inline constexpr const char* kHand = R"svg(
<path d="M8 13.5V6a1.5 1.5 0 0 1 3 0v5"/>
<path d="M11 10.5V4.5a1.5 1.5 0 0 1 3 0v6.5"/>
<path d="M14 11V6a1.5 1.5 0 0 1 3 0v6"/>
<path d="M17 12V9a1.5 1.5 0 0 1 3 0v6.5c0 3.6-2.6 6-6.2 6H12.6c-1.9 0-3.2-.7-4.3-1.9l-3.6-3.9a1.6 1.6 0 0 1 2.3-2.2L8 15.2" fill="#1B1F2A"/>
)svg";

inline constexpr const char* kMove = R"svg(
<path d="M12 3v18M3 12h18"/>
<path d="M9 6l3-3 3 3M9 18l3 3 3-3M6 9l-3 3 3 3M18 9l3 3-3 3"/>
<circle cx="12" cy="12" r="1.7" fill="#38BDF8" stroke="none"/>
)svg";

inline constexpr const char* kSelectRect = R"svg(
<rect x="4" y="5.5" width="16" height="13" rx="1" stroke="#38BDF8" stroke-dasharray="3 2.4"/>
<path d="M15 14l5.5 2.2-2.4.9-.9 2.4z" fill="#D5DBE8" stroke-width="1.2"/>
)svg";

inline constexpr const char* kSelectLasso = R"svg(
<path d="M12 4c4.7 0 8.5 1.9 8.5 5s-3.8 5-8.5 5-8.5-1.9-8.5-5S7.3 4 12 4z" stroke="#38BDF8" stroke-dasharray="3 2.4"/>
<path d="M9.5 13.6c-.4 2.4-1.6 4.2-3.3 5.4"/>
<circle cx="5.7" cy="19.4" r="1.4" fill="#1B1F2A"/>
)svg";

// Caneta de seleção: contorno tracejado (a seleção) e uma ponta de caneta entrando nele.
inline constexpr const char* kSelectPen = R"svg(
<circle cx="9" cy="14" r="6" stroke="#38BDF8" stroke-dasharray="3 2"/>
<path d="M12 12l7-7 2 2-7 7-3 1z" fill="#D5DBE8" stroke-width="1"/>
)svg";

// Borracha de seleção: o mesmo contorno e um bloco de borracha tirando um pedaço.
inline constexpr const char* kSelectEraser = R"svg(
<circle cx="9" cy="14" r="6" stroke="#38BDF8" stroke-dasharray="3 2"/>
<path d="M13 11l5-5 3 3-5 5z" fill="#D5DBE8" stroke-width="1"/>
<path d="M11 13l2-2 3 3-2 2z" stroke-width="1"/>
)svg";

inline constexpr const char* kWand = R"svg(
<path d="M4 20l9-9"/>
<path d="M17 2.5l1.3 3.2 3.2 1.3-3.2 1.3L17 11.5l-1.3-3.2L12.5 7l3.2-1.3z" fill="#38BDF8" stroke="#38BDF8" stroke-width="1.2"/>
<path d="M7 5v3M5.5 6.5h3M20 16v3M18.5 17.5h3" stroke="#38BDF8" stroke-width="1.2"/>
)svg";

inline constexpr const char* kEyedropper = R"svg(
<g transform="rotate(45 12 12)">
<rect x="9.2" y="1.5" width="5.6" height="5" rx="2.4" fill="#F472B6" stroke="#F472B6"/>
<rect x="7.5" y="6.5" width="9" height="2.2" rx="1" fill="#1B1F2A"/>
<path d="M9.8 8.7h4.4v8.3L12 21.5 9.8 17z" fill="#1B1F2A"/>
<path d="M9.8 13.5h4.4V17L12 21.5 9.8 17z" fill="#38BDF8" stroke="none"/>
</g>
)svg";

inline constexpr const char* kCrop = R"svg(
<path d="M6 2.5v15.5h15.5"/>
<path d="M2.5 6H18v15.5"/>
)svg";

inline constexpr const char* kZoom = R"svg(
<circle cx="10.500" cy="10.500" r="6.300" fill="#1B1F2A"/>
<path d="M15.200 15.200l5.300 5.300" stroke-width="2.4"/>
<path d="M10.500 8v5M8 10.500h5" stroke="#38BDF8"/>
)svg";

inline constexpr const char* kRotate = R"svg(
<path d="M20 12a8 8 0 1 1-2.6-5.9"/>
<path d="M20.5 3.5v4.8h-4.8"/>
<circle cx="12" cy="12" r="1.7" fill="#38BDF8" stroke="none"/>
)svg";

inline constexpr const char* kRuler = R"svg(
<g transform="rotate(-45 12 12)">
<rect x="2.500" y="8.500" width="19" height="7" rx="1.200" fill="#1B1F2A"/>
<path d="M6 8.500v2.600M9 8.500v3.600M12 8.500v2.600M15 8.500v3.600M18 8.500v2.600" stroke="#38BDF8" stroke-width="1.2"/>
</g>
)svg";

// F22: liquify, uma gota com a onda da deformação.
inline constexpr const char* kLiquify = R"svg(
<circle cx="12" cy="12" r="9" fill="#1B1F2A"/>
<path d="M6 13c2-5 4 3 6 0s4-5 6 0" stroke="#38BDF8"/>
)svg";

// F54: formas, um retângulo e uma elipse.
inline constexpr const char* kShape = R"svg(
<rect x="3" y="3.500" width="12" height="10" rx="1" fill="#1B1F2A"/>
<circle cx="15.500" cy="15" r="5.500" fill="#1B1F2A" stroke="#38BDF8"/>
)svg";

// ---- Pintura -------------------------------------------------------------------------------

inline constexpr const char* kPenNib = R"svg(
<path d="M12 2.5l6 8.2-2.1 10H8.1L6 10.7z" fill="#1B1F2A"/>
<path d="M12 2.5v8.3" stroke="#38BDF8"/>
<circle cx="12" cy="12.4" r="1.5" fill="#38BDF8" stroke="none"/>
<path d="M8.4 17.5h7.2" stroke-width="1.2"/>
)svg";

inline constexpr const char* kPencil = R"svg(
<path d="M4 20l1.1-4.6L16.2 4.3a2.1 2.1 0 0 1 3 0l.5.5a2.1 2.1 0 0 1 0 3L8.6 18.9z" fill="#1B1F2A"/>
<path d="M14 6.5l3.5 3.5" stroke-width="1.2"/>
<path d="M4 20l1.1-4.6 3.5 3.5z" fill="#F59E0B" stroke="#F59E0B" stroke-width="1.2"/>
)svg";

inline constexpr const char* kMarker = R"svg(
<g transform="rotate(45 12 12)">
<rect x="8.8" y="2" width="6.4" height="12" rx="1.6" fill="#1B1F2A"/>
<path d="M8.8 14h6.4l-1.2 5.2a1 1 0 0 1-1 .8h-2a1 1 0 0 1-1-.8z" fill="#34D399" stroke="#34D399"/>
<path d="M8.8 6h6.4" stroke-width="1.2"/>
</g>
)svg";

inline constexpr const char* kAirbrush = R"svg(
<g transform="rotate(45 12 12)">
<rect x="9.500" y="1.500" width="5" height="8.500" rx="1.600" fill="#1B1F2A"/>
<path d="M14.500 3.500h1.800a.7.7 0 0 1 .7.7v2.600a.7.7 0 0 1-.7.7h-1.800" stroke-width="1.300"/>
<path d="M9.500 10h5l-1.400 3.800h-2.200z" fill="#1B1F2A"/>
<circle cx="12" cy="16.200" r=".8" fill="#38BDF8" stroke="none"/>
<circle cx="10.300" cy="18.200" r=".8" fill="#38BDF8" stroke="none"/>
<circle cx="13.700" cy="18.200" r=".8" fill="#38BDF8" stroke="none"/>
<circle cx="8.500" cy="20.600" r=".9" fill="#38BDF8" stroke="none"/>
<circle cx="12" cy="20.200" r=".9" fill="#38BDF8" stroke="none"/>
<circle cx="15.500" cy="20.600" r=".9" fill="#38BDF8" stroke="none"/>
</g>
)svg";

inline constexpr const char* kBrush = R"svg(
<path d="M20.5 3.5L12.5 11.5" stroke-width="2.4"/>
<path d="M11 10l3 3" stroke-width="1.2"/>
<path d="M11.6 11.4c-2.6-.6-5 1-5.3 3.4-.2 1.7-1.1 3-2.8 4 3.4.9 7.4-.1 8.4-3.5.4-1.3.2-2.9-.3-3.9z" fill="#F59E0B" stroke="#F59E0B"/>
)svg";

inline constexpr const char* kWater = R"svg(
<path d="M19.5 3L12 10.5" stroke-width="2.4"/>
<path d="M10.6 9.2l3 3" stroke-width="1.2"/>
<path d="M11 10.8c-2.4-.5-4.6 1-4.9 3.2-.2 1.6-1 2.8-2.6 3.7 3.1.8 6.8-.1 7.7-3.2.3-1.2.2-2.7-.2-3.7z" fill="#F59E0B" stroke="#F59E0B"/>
<path d="M18.5 12.8c2 2.4 3.2 4 3.2 5.5a3.2 3.2 0 0 1-6.4 0c0-1.5 1.2-3.1 3.2-5.5z" fill="#38BDF8" stroke="#38BDF8"/>
)svg";

inline constexpr const char* kEraser = R"svg(
<g transform="rotate(-45 12 12)">
<rect x="3" y="8.500" width="18" height="7" rx="1.800" fill="#1B1F2A"/>
<path d="M12 8.500h7.200a1.800 1.800 0 0 1 1.800 1.800v3.400a1.800 1.800 0 0 1-1.800 1.800H12z" fill="#F87171" stroke="#F87171"/>
</g>
<path d="M12 20.500h9"/>
)svg";

inline constexpr const char* kBlend = R"svg(
<path d="M9 3.5c3 3.5 5 5.9 5 8.4a5 5 0 0 1-10 0c0-2.5 2-4.9 5-8.4z" fill="#38BDF8" fill-opacity=".85" stroke="#38BDF8"/>
<path d="M15.5 8.5c3 3.5 5 5.9 5 8.4a5 5 0 0 1-10 0c0-2.5 2-4.9 5-8.4z" fill="#E879F9" fill-opacity=".75" stroke="#E879F9"/>
)svg";

inline constexpr const char* kBucket = R"svg(
<g transform="rotate(-18 11 13)">
<path d="M5 9.500h12l-1.500 9.600a1.500 1.500 0 0 1-1.500 1.300H8a1.500 1.500 0 0 1-1.500-1.300z" fill="#1B1F2A"/>
<path d="M5 9.500a6 2 0 0 1 12 0" stroke="#38BDF8"/>
<path d="M5.500 9.500C5.500 3 16.500 3 16.500 9.500" stroke-width="1.2"/>
</g>
<path d="M20 13.500c1.400 1.800 2.200 3 2.200 4a2.200 2.200 0 0 1-4.400 0c0-1 .8-2.200 2.200-4z" fill="#38BDF8" stroke="#38BDF8"/>
)svg";

inline constexpr const char* kGradient = R"svg(
<defs><linearGradient id="g" x1="0" y1="0" x2="1" y2="0">
<stop offset="0" stop-color="#38BDF8"/><stop offset="1" stop-color="#1B1F2A"/>
</linearGradient></defs>
<rect x="3.500" y="7" width="17" height="10" rx="2" fill="url(#g)"/>
)svg";

// ---- Linework (vetorial) -------------------------------------------------------------------
// Nó = quadrado escuro com borda de destaque.

#define DRAW_SVG_NODE(x, y) \
    "<rect x=\"" #x "\" y=\"" #y "\" width=\"3.6\" height=\"3.6\" rx=\".5\" fill=\"#1B1F2A\" stroke=\"#38BDF8\" stroke-width=\"1.2\"/>"

inline constexpr const char* kLwPen =
    R"svg(<path d="M3 18C7.500 5 12.500 21 19 8"/>
<path d="M15.500 13.500L19 8" stroke="#38BDF8" stroke-width="2.6"/>
<path d="M19 8l2-3.500" stroke="#38BDF8" stroke-width="1.2"/>)svg";

inline constexpr const char* kLwCurve =
    R"svg(<path d="M3 18C7.500 5 12.500 21 21 6"/>
<path d="M3 18L6 8M21 6l-3 10" stroke="#38BDF8" stroke-width="1.2" stroke-dasharray="1.6 1.6"/>)svg"
    DRAW_SVG_NODE(1.2, 16.2) DRAW_SVG_NODE(10.2, 10.2) DRAW_SVG_NODE(19.2, 4.2);

inline constexpr const char* kLwLine =
    R"svg(<path d="M3 19L10 5l11 9" stroke-linejoin="miter"/>)svg"
    DRAW_SVG_NODE(1.2, 17.2) DRAW_SVG_NODE(8.2, 3.2) DRAW_SVG_NODE(19.2, 12.2);

inline constexpr const char* kLwEdit =
    R"svg(<path d="M3 15C7 4 12 17 21 7"/>
<path d="M6.500 13.500l9-5" stroke="#38BDF8" stroke-width="1.2" stroke-dasharray="1.6 1.6"/>
<path d="M13 13.500v8l2.200-2 1.600 3.400 1.900-.9-1.600-3.300 3-.3z" fill="#D5DBE8" stroke="#1B1F2A" stroke-width="1.2"/>)svg"
    DRAW_SVG_NODE(8.7, 9.7);

inline constexpr const char* kLwPressure =
    R"svg(<path d="M4 8c6 0 11.500 2.200 17 4-5.500 1.800-11 4-17 4z" fill="#D5DBE8"/>)svg"
    DRAW_SVG_NODE(2.2, 10.2);

inline constexpr const char* kLwWeight = R"svg(
<path d="M4.500 6h15" stroke-width="1.2"/>
<path d="M4.500 12h15" stroke-width="2.4"/>
<path d="M4.500 18.500h15" stroke-width="3.800"/>
)svg";

inline constexpr const char* kLwColor = R"svg(
<path d="M3 17C7 5 12 18 19 7"/>
<rect x="12.500" y="14" width="8" height="7" rx="1.500" fill="#38BDF8" stroke="#D5DBE8" stroke-width="1.2"/>
)svg";

inline constexpr const char* kLwEraser = R"svg(
<path d="M3 17C7 5 12 18 19 7"/>
<path d="M13 14l7 7M20 14l-7 7" stroke="#F87171" stroke-width="2.2"/>
)svg";

#undef DRAW_SVG_NODE

// Espessuras por tamanho de ícone (unidades da grade 24): ícones pequenos engrossam para
// manter ~1.2 px de traço na tela; os traços de detalhe (marcados 1.2 nos corpos) seguem junto.
struct SvgStroke {
    int max_size_px;
    const char* base;
    const char* detail;
    bool coarse_dashes;
};
inline constexpr SvgStroke kSvgStrokes[] = {
    {12, "2.6", "2", true},
    {16, "2", "1.6", false},
    {20, "1.8", "1.4", false},
    {1 << 20, "1.6", "1.2", false},
};
inline constexpr int kSvgOversample = 2;

// As cores dos corpos são as do tema escuro; no claro, cada uma vira a equivalente.
inline QByteArray WithThemeColors(QByteArray doc) {
    for (const char* color : {"#D5DBE8", "#38BDF8", "#1B1F2A", "#F59E0B", "#F472B6", "#F87171"}) {
        doc.replace(color, LiveTheme::Tone(QColor(QLatin1String(color))).name().toLatin1());
    }
    return doc;
}

inline QIcon DrawToolSvg(const char* body, int size) {
    const SvgStroke* stroke = kSvgStrokes;
    while (size > stroke->max_size_px) {
        ++stroke;
    }
    QByteArray inner(body);
    inner.replace("stroke-width=\"1.2\"", QByteArray("stroke-width=\"") + stroke->detail + "\"");
    if (stroke->coarse_dashes) {
        inner.replace("stroke-dasharray=\"3 2.4\"", "stroke-dasharray=\"5 4\"");
        inner.replace("stroke-dasharray=\"1.6 1.6\"", "");
    }
    const QByteArray doc = QByteArray(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" "
        "stroke=\"#D5DBE8\" stroke-width=\"") + stroke->base +
        "\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" + inner + "</svg>";
    QSvgRenderer renderer(WithThemeColors(doc));
    QPixmap pix(size * kSvgOversample, size * kSvgOversample);
    pix.fill(Qt::transparent);
    pix.setDevicePixelRatio(kSvgOversample);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&p, QRectF(0, 0, size, size));
    p.end();
    return QIcon(pix);
}

// `body` é uma das constantes deste arquivo: vive enquanto o programa viver.
inline QIcon RenderToolSvg(const char* body, int size) {
    return LiveTheme::Icon([body, size]() { return DrawToolSvg(body, size); });
}

} // namespace Draw::ToolSvg
