#include "../src/ui/dialogs/about_dialog.hpp"
#include <QApplication>
#include <QLabel>
#include <cassert>
#include <iostream>

using namespace Draw;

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
