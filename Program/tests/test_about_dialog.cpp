#include "../src/ui/dialogs/about_dialog.hpp"
#include <QApplication>
#include <QLabel>
#include <QMouseEvent>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void Click(QWidget& widget) {
    const QPointF at = widget.rect().center();
    for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        const bool pressed = type == QEvent::MouseButtonPress;
        QMouseEvent event(type, at, widget.mapToGlobal(at), Qt::LeftButton,
                          pressed ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&widget, &event);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    std::cout << "[Teste 1] Testando AboutDialog::DialogType::Program..." << std::endl;
    {
        AboutDialog dlg(AboutDialog::DialogType::Program);
        auto labels = dlg.findChildren<QLabel*>();
        assert(!labels.isEmpty());
        bool found_simd = false;
        bool found_cxx20 = false;
        for (auto* lbl : labels) {
            if (lbl->text().contains("SIMD")) {
                found_simd = true;
                std::cout << "  Texto do motor detectado: " << lbl->text().toStdString() << std::endl;
            }
            if (lbl->text().contains("C++20")) {
                found_cxx20 = true;
            }
        }
        assert(found_simd);
        assert(found_cxx20);
        std::cout << "  -> Program OK!" << std::endl;
    }

    std::cout << "[Teste 2] Testando AboutDialog::DialogType::Sumi..." << std::endl;
    {
        AboutDialog dlg(AboutDialog::DialogType::Sumi);
        auto labels = dlg.findChildren<QLabel*>();
        assert(!labels.isEmpty());
        // Os nomes rejeitados: só a partir do quinto clique na Sumi, um por clique, em roda.
        auto* doodle = dlg.findChild<QLabel*>("lblDoodle");
        auto* subtitle = dlg.findChild<QLabel*>("lblSubtitle");
        assert(doodle && subtitle);
        const QString before = subtitle->text();
        for (int click = 0; click < 4; ++click) {
            Click(*doodle);
        }
        assert(subtitle->text() == before);
        Click(*doodle);
        const QString first = subtitle->text();
        assert(first.contains("RIP") && first.contains("Raster Illustrator Program"));
        Click(*doodle);
        assert(subtitle->text() != first && subtitle->text() != before);
        std::cout << "  -> Sumi OK!" << std::endl;
    }

    std::cout << "[Teste 3] Testando AboutDialog::DialogType::Credits..." << std::endl;
    {
        AboutDialog dlg(AboutDialog::DialogType::Credits);
        auto labels = dlg.findChildren<QLabel*>();
        assert(!labels.isEmpty());
        bool found_qt = false;
        for (auto* lbl : labels) {
            if (lbl->text().contains("Qt")) {
                found_qt = true;
                std::cout << "  Texto de creditos detectado: " << lbl->text().toStdString() << std::endl;
            }
        }
        assert(found_qt);
        std::cout << "  -> Credits OK!" << std::endl;
    }

    std::cout << "Todos os testes de AboutDialog passaram com sucesso!" << std::endl;
    return 0;
}
