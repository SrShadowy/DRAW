#include "kpp_dynamics.hpp"
#include "brush_texture_qt.hpp"
#include <QByteArray>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>

namespace Draw {
namespace {

constexpr int kHalf = 2;
constexpr double kCurveLow = 0;
constexpr double kCurveHigh = 1;
constexpr double kByteMaxValue = 255;
const char* const kSprayPaintOp = "spraybrush";
const char* const kSketchPaintOp = "sketchbrush";

bool Flag(const QHash<QString, QString>& params, const char* key) {
    return params.value(QLatin1String(key)).trimmed() == u"true";
}

// A opacidade do Krita não tem "PressureOpacity" (vale sempre); ausente = ligado.
bool OptionEnabled(const QHash<QString, QString>& params, const char* key) {
    return !params.contains(QLatin1String(key)) || Flag(params, key);
}

double Number(const QHash<QString, QString>& params, const char* key, double fallback) {
    bool ok = false;
    const double value = params.value(QLatin1String(key)).trimmed().toDouble(&ok);
    return ok ? value : fallback;
}

// Faixa de saída da curva de um sensor ("x,y;x,y;"). Sem curva = linear 0..1 (padrão do Krita).
struct FuzzyRange {
    bool present = false;
    double low = kCurveLow;
    double high = kCurveHigh;
    double at_zero = kCurveLow;   // saída com entrada 0 (o 1º ponto da curva)
};

void ReadCurve(const QString& text, FuzzyRange& range) {
    bool any = false;
    double low = kCurveHigh;
    double high = kCurveLow;
    double first_x = kCurveHigh;
    for (const QString& point : text.split(u';', Qt::SkipEmptyParts)) {
        const QStringList xy = point.split(u',');
        bool ok_x = false;
        bool ok_y = false;
        const double x = xy.size() == kHalf ? xy[0].toDouble(&ok_x) : 0;
        const double y = xy.size() == kHalf ? xy[1].toDouble(&ok_y) : 0;
        if (!ok_x || !ok_y) continue;
        low = std::min(low, y);
        high = std::max(high, y);
        if (!any || x < first_x) {
            first_x = x;
            range.at_zero = std::clamp(y, kCurveLow, kCurveHigh);
        }
        any = true;
    }
    if (any) {
        range.low = std::clamp(low, kCurveLow, kCurveHigh);
        range.high = std::clamp(high, kCurveLow, kCurveHigh);
    }
}

// O sensor pode ser o próprio <params id="..."> ou um <ChildSensor id="..."> de "sensorslist".
FuzzyRange FindSensor(const QString& sensor_xml, QStringView sensor_id) {
    FuzzyRange range;
    QXmlStreamReader reader(sensor_xml);
    int fuzzy_depth = -1;
    int depth = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement()) {
            if (depth == fuzzy_depth) {
                fuzzy_depth = -1;
            }
            --depth;
            continue;
        }
        if (!reader.isStartElement()) continue;
        ++depth;
        if (reader.attributes().value("id") == sensor_id) {
            range.present = true;
            fuzzy_depth = depth;
        } else if (fuzzy_depth >= 0 && reader.name() == u"curve") {
            ReadCurve(reader.readElementText(), range);
            --depth;   // readElementText consome o fim do <curve>
        }
    }
    return range;
}

void MapSpray(const QHash<QString, QString>& params, double size_px, KritaDynamics& out) {
    const double area = Number(params, "Spray/diameter", size_px) * Number(params, "Spray/scale", kCurveHigh);
    out.variation.scatter = area / kHalf / size_px;
    out.variation.dab_count = static_cast<int>(Number(params, "Spray/particleCount", 1));
    out.spacing = Number(params, "Spray/spacing", kCurveHigh) * area / size_px;
    if (Flag(params, "ShapeDynamics/enabled")) {
        if (Flag(params, "ShapeDynamics/randomSize")) {
            out.variation.size_jitter = kCurveHigh;   // o spray sorteia a escala em 0..1
        }
        if (Flag(params, "ShapeDynamics/randomRotation")) {
            out.variation.rotation_jitter_deg =
                Number(params, "ShapeDynamics/randomRotationWeight", kCurveHigh) * kMaxRotationJitterDeg;
        }
    }
    if (Flag(params, "ColorOption/useRandomOpacity")) {
        out.variation.opacity_jitter = kCurveHigh;
    }
}

// Pincel de pixels (e demais motores com sensores): cada opção vale só com o seu "Pressure<X>" ligado.
void MapSensors(const QHash<QString, QString>& params, KritaDynamics& out) {
    const FuzzyRange size = FindSensor(params.value("SizeSensor"), u"fuzzy");
    if (Flag(params, "PressureSize") && size.present) {
        out.variation.size_jitter = kCurveHigh - size.low;
    }
    const FuzzyRange opacity = FindSensor(params.value("OpacitySensor"), u"fuzzy");
    if (OptionEnabled(params, "PressureOpacity") && opacity.present) {
        out.variation.opacity_jitter = kCurveHigh - opacity.low;
    }
    const FuzzyRange rotation = FindSensor(params.value("RotationSensor"), u"fuzzy");
    if (Flag(params, "PressureRotation") && rotation.present) {
        out.variation.rotation_jitter_deg = (rotation.high - rotation.low) * kMaxRotationJitterDeg;
    }
    // O espalhamento do Krita é sempre sorteado; o sensor só escala o alcance.
    if (Flag(params, "PressureScatter")) {
        out.variation.scatter = Number(params, "ScatterValue", kCurveLow);
    }
}

// Ponto de pressão zero das curvas de pressão: o "mínimo" de tamanho/opacidade do DRAW. Opção
// desligada, ou sem sensor de pressão, = a pressão não mexe (mínimo 1).
void MapPressure(const QHash<QString, QString>& params, KritaDynamics& out) {
    const FuzzyRange size = FindSensor(params.value("SizeSensor"), u"pressure");
    out.min_size_ratio = Flag(params, "PressureSize") && size.present ? size.at_zero : kCurveHigh;
    const FuzzyRange opacity = FindSensor(params.value("OpacitySensor"), u"pressure");
    out.min_density_ratio = OptionEnabled(params, "PressureOpacity") && opacity.present ? opacity.at_zero : kCurveHigh;
}

// F18: motor "sketchbrush". A "opacidade pela distância" do Krita arredonda (1 − d²/R²) para 0 ou 1:
// só liga quem está a menos de R/√2 — o mesmo que um raio √2 menor, então o tamanho é reduzido.
void MapSketch(const QHash<QString, QString>& params, KritaDynamics& out) {
    out.sketch.enabled = true;
    out.sketch.line_width = Number(params, "Sketch/lineWidth", kCurveHigh);
    out.sketch.offset = Number(params, "Sketch/offset", kCurveLow) / kPercentScale;
    out.sketch.density = Number(params, "Sketch/probability", kCurveHigh);
    out.sketch.magnetify = !params.contains("Sketch/magnetify") || Flag(params, "Sketch/magnetify");
    out.sketch.link_previous = !params.contains("Sketch/makeConnection") || Flag(params, "Sketch/makeConnection");
    if (Flag(params, "Sketch/distanceOpacity")) {
        out.size_scale = kCurveHigh / std::sqrt(static_cast<double>(kHalf));
    }
}

// F19: textura de padrão (Texture/Pattern/*). O PNG vem em base64 DUAS vezes (parâmetro
// "bytearray" do Krita guardando o base64 do PNG). Modos: 0 multiplicar, 1 subtrair; os demais do
// Krita caem em multiplicar. A força pela pressão segue o ponto de pressão zero da curva.
void MapTexture(const QHash<QString, QString>& params, KritaDynamics& out) {
    if (!Flag(params, "Texture/Pattern/Enabled")) return;
    const QByteArray png = QByteArray::fromBase64(QByteArray::fromBase64(
        params.value("Texture/Pattern/Pattern").trimmed().toLatin1()));
    PatternAdjust adjust;
    adjust.scale = Number(params, "Texture/Pattern/Scale", kCurveHigh);
    adjust.brightness = Number(params, "Texture/Pattern/Brightness", kCurveLow);
    adjust.contrast = Number(params, "Texture/Pattern/Contrast", kCurveHigh);
    adjust.invert = Flag(params, "Texture/Pattern/Invert");
    adjust.cutoff_policy = static_cast<int>(Number(params, "Texture/Pattern/CutoffPolicy", kCurveLow));
    adjust.cutoff_left = static_cast<int>(Number(params, "Texture/Pattern/CutoffLeft", kCurveLow));
    adjust.cutoff_right = static_cast<int>(Number(params, "Texture/Pattern/CutoffRight", kByteMaxValue));
    out.texture.image = PatternToTextureImage(QImage::fromData(png, "PNG"), adjust);
    const int mode = static_cast<int>(Number(params, "Texture/Pattern/TexturingMode", kCurveLow));
    out.texture.mode = mode == static_cast<int>(BrushTextureMode::Subtract) ? BrushTextureMode::Subtract
                                                                           : BrushTextureMode::Multiply;
    out.texture.strength = Number(params, "Texture/Pattern/Strength", kCurveHigh) *
                           Number(params, "Texture/Strength/Value", kCurveHigh);
    const FuzzyRange pressure = FindSensor(params.value("Texture/Strength/Sensor"), u"pressure");
    out.texture.min_strength_ratio =
        Flag(params, "PressureTexture/Strength/") && pressure.present ? pressure.at_zero : kCurveHigh;
}

void MapAirbrush(const QHash<QString, QString>& params, KritaDynamics& out) {
    out.variation.airbrush = Flag(params, "PaintOpSettings/isAirbrushing");
    out.variation.airbrush_rate = Number(params, "PaintOpSettings/rate", kDefaultAirbrushRate);
}

} // namespace

KritaDynamics MapKritaDynamics(const QHash<QString, QString>& params, double size_px) {
    KritaDynamics out;
    if (size_px <= 0) return out;
    const QString paintop = params.value("paintop").trimmed();
    MapPressure(params, out);
    MapTexture(params, out);
    if (paintop == QLatin1String(kSprayPaintOp)) {
        MapSpray(params, size_px, out);
    } else if (paintop == QLatin1String(kSketchPaintOp)) {
        MapSketch(params, out);
    } else {
        MapSensors(params, out);
    }
    MapAirbrush(params, out);
    return out;
}

} // namespace Draw
