// Sonda de medição (não é teste do CTest): trocar de cor na janela inteira do programa. Mostra
// quanto a troca segura a mão (o clique na roda até a janela responder) e quanto a interface para
// DEPOIS dela, quando os painéis e os arquivos são atualizados com atraso: é a travada que cai em
// cima do traço seguinte. "maior parada" é o evento mais demorado do laço, com quem o recebeu.
// Uso: color_change_probe [trocas] [pasta_de_dados]   (padrão 8 e uma pasta temporária). A pasta diz qual
// disco é medido: /tmp costuma ser memória, onde gravar não custa nada.
#include "../src/io/user_settings_palette_io.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QTabWidget>
#include <QTemporaryDir>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultChanges = 8;
constexpr int kStartupSettleMs = 1500;
constexpr int kSettleMs = 1200;   // passa da pausa das recentes e do atraso das gravações
constexpr double kReportedStallMs = 1;

using Clock = std::chrono::steady_clock;

double Since(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

struct Stall {
    double ms = 0;
    std::string who;
};

// Cronometra cada evento de fora (os que um evento dispara por dentro contam nele).
class TimedApplication : public QApplication {
public:
    using QApplication::QApplication;
    std::vector<Stall> stalls;
    double worst_ms = 0;
    double total_ms = 0;

    bool notify(QObject* receiver, QEvent* event) override {
        if (depth_ > 0) {
            return QApplication::notify(receiver, event);
        }
        const std::string who = std::string(receiver->metaObject()->className()) + "/" +
                                receiver->objectName().toStdString() + " evento " + std::to_string(event->type());
        ++depth_;
        const auto start = Clock::now();
        const bool result = QApplication::notify(receiver, event);
        const double ms = Since(start);
        --depth_;
        worst_ms = std::max(worst_ms, ms);
        total_ms += ms;
        if (ms >= kReportedStallMs) {
            stalls.push_back({ms, who});
        }
        return result;
    }
    void Restart() {
        stalls.clear();
        worst_ms = total_ms = 0;
    }

private:
    int depth_ = 0;
};

// O tempo inteiro, com o laço rodando (PumpEventsFor volta no primeiro evento).
void RunFor(int ms) {
    const auto start = Clock::now();
    while (Since(start) < ms) {
        DrawTest::PumpEventsFor(1);
    }
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

} // namespace

int main(int argc, char** argv) {
    const QTemporaryDir scratch;
    qputenv("XDG_DATA_HOME", argc > 2 ? QByteArray(argv[2]) : scratch.path().toUtf8());
    TimedApplication app(argc, argv);
    const int changes = std::max(1, argc > 1 ? std::atoi(argv[1]) : kDefaultChanges);
    StartMain window;
    window.resize(1600, 900);
    window.show();
    for (uint32_t i = 0; i < kMaxRecentColors; ++i) {   // a lista cheia, como a de quem já usa o programa
        window.SettingsStore().AddRecentColor(Color32(static_cast<uint8_t>(i * 10), 90, 40, 255));
    }
    auto* tabs = window.findChild<QTabWidget*>("colorTabs");
    tabs->setCurrentWidget(window.findChild<ColorPaletteWidget*>());   // as amostras à mostra: o caso mais caro
    RunFor(kStartupSettleMs);
    auto* wheel = window.findChild<ColorWheelWidget*>("colorWheel");
    const QRectF area = wheel->ShapeLayout().sv_rect;

    std::vector<double> clicks;
    std::vector<double> worst;
    std::vector<double> totals;
    for (int i = 0; i < changes; ++i) {
        const double along = (i + 0.5) / changes;
        const QPointF at(area.left() + area.width() * along, area.top() + area.height() * (1 - along) * 0.9);
        app.Restart();
        const auto start = Clock::now();
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, at, at, Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(wheel, &event);
        }
        QApplication::processEvents();
        clicks.push_back(Since(start));
        app.Restart();
        RunFor(kSettleMs);
        worst.push_back(app.worst_ms);
        totals.push_back(app.total_ms);
        if (i + 1 == changes) {
            for (const Stall& stall : app.stalls) {
                std::printf("    %6.1f ms  %s\n", stall.ms, stall.who.c_str());
            }
        }
    }
    std::printf("trocar de cor, %d trocas: clique %.1f ms (pior %.1f) | depois: maior parada %.1f ms (pior %.1f), soma %.1f ms\n",
                changes, Median(clicks), *std::max_element(clicks.begin(), clicks.end()), Median(worst),
                *std::max_element(worst.begin(), worst.end()), Median(totals));
    return 0;
}
