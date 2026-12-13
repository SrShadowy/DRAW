// F47 — digitar o valor nos sliders do pincel: a caixa ao lado de cada slider aceita o número pelo
// teclado. O tamanho é em px (exato, com vírgula ou ponto); as outras linhas são o valor do slider.
// Enter aplica, Esc e texto inválido voltam ao valor de antes, e slider, caixa e pincel andam juntos.
#include "../src/ui/tool_panels/slider_value_edit.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSlider>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Draw;

namespace {

// Ordem das linhas do painel: tamanho, tamanho mínimo, densidade.
constexpr int kSizeRow = 0;
constexpr int kDensityRow = 2;
// Duas larguras de painel: estreito e largo.
constexpr int kPanelWidths[] = {260, 420};
constexpr int kPanelHeight = 760;
constexpr int kDensityPercentMax = 100;
// Folga das bordas da caixa em volta do texto.
constexpr int kBoxPaddingPx = 8;

struct Row {
    QSlider* slider = nullptr;
    QLineEdit* box = nullptr;
};

Row RowAt(ToolPanelWidget& panel, int index) {
    const auto sliders = panel.findChildren<QSlider*>();
    assert(sliders.size() > index);
    Row row;
    row.slider = sliders[index];
    row.box = row.slider->parentWidget()->findChild<QLineEdit*>();
    assert(row.box != nullptr);
    return row;
}

void SendKey(QWidget& target, int key, const QString& text = {}) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
    QApplication::sendEvent(&target, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, text);
    QApplication::sendEvent(&target, &release);
}

// Clica na caixa (foco), troca o texto pelo digitado e termina com `end_key` (Enter ou Esc).
void TypeInBox(QLineEdit& box, const QString& text, int end_key = Qt::Key_Return) {
    box.setFocus(Qt::MouseFocusReason);
    QApplication::processEvents();
    assert(box.hasFocus());
    box.selectAll();
    if (text.isEmpty()) {
        SendKey(box, Qt::Key_Delete);
    }
    for (const QChar ch : text) {
        SendKey(box, 0, QString(ch));
    }
    SendKey(box, end_key);
    QApplication::processEvents();
}

struct Fixture {
    ToolPanelWidget panel;
    int params_signals = 0;

    explicit Fixture(int width) {
        panel.resize(width, kPanelHeight);
        panel.show();
        panel.activateWindow();
        QApplication::processEvents();
        panel.SelectTool(ToolId::Pen);
        QApplication::processEvents();
        QObject::connect(&panel, &ToolPanelWidget::paramsChanged, [this](const BrushParams&) {
            ++params_signals;
        });
    }
};

void TestParseNumber() {
    std::cout << "[1] numero com virgula ou ponto; vazio e lixo nao valem..." << std::endl;
    double value = -1;
    assert(SliderValueEdit::ParseNumber("20", value) && value == 20);
    assert(SliderValueEdit::ParseNumber("2,5", value) && value == 2.5);
    assert(SliderValueEdit::ParseNumber(" 2.5 ", value) && value == 2.5);
    value = -1;
    assert(!SliderValueEdit::ParseNumber("", value));
    assert(!SliderValueEdit::ParseNumber(",", value));
    assert(!SliderValueEdit::ParseNumber("abc", value));
    assert(value == -1);   // falhou: não mexe na saída
}

void TestTypeExactSize() {
    std::cout << "[2] digitar 20 e 2,5 da exatamente esses tamanhos, em duas larguras..." << std::endl;
    for (const int width : kPanelWidths) {
        Fixture f(width);
        const Row size = RowAt(f.panel, kSizeRow);

        TypeInBox(*size.box, "20");
        assert(f.panel.CurrentParams().size == 20);
        assert(size.box->text() == "20");
        assert(size.slider->value() == ToolPanelWidget::BrushSizeToSlider(20));
        assert(f.params_signals == 1);     // uma mudança, um aviso (sem eco do slider)
        assert(!size.box->hasFocus());     // o teclado volta para os atalhos

        TypeInBox(*size.box, "2,5");
        assert(f.panel.CurrentParams().size == 2.5);
        assert(size.box->text() == "2.5");
        assert(size.slider->value() == ToolPanelWidget::BrushSizeToSlider(2.5));
        assert(f.params_signals == 2);

        // A caixa comporta o maior tamanho sem cortar.
        assert(size.box->width() == kSliderValueBoxWidthPx);
        assert(size.box->fontMetrics().horizontalAdvance("5000") + kBoxPaddingPx <= size.box->width());
    }
}

void TestSizeLimitsAndGrid() {
    std::cout << "[3] fora da faixa limita; a grade e a do slider (decimal abaixo de 10)..." << std::endl;
    Fixture f(kPanelWidths[0]);
    const Row size = RowAt(f.panel, kSizeRow);

    TypeInBox(*size.box, "99999");
    assert(f.panel.CurrentParams().size == kMaxBrushSizePx);
    assert(size.box->text() == "5000");

    TypeInBox(*size.box, "0");
    assert(f.panel.CurrentParams().size == kMinBrushSizePx);
    assert(size.box->text() == "0.5");

    TypeInBox(*size.box, "12.4");
    assert(f.panel.CurrentParams().size == 12);
    assert(size.box->text() == "12");
}

void TestInvalidAndEscapeRestore() {
    std::cout << "[4] vazio e Esc voltam ao valor de antes, sem mexer no pincel..." << std::endl;
    Fixture f(kPanelWidths[1]);
    const Row size = RowAt(f.panel, kSizeRow);
    TypeInBox(*size.box, "30");
    assert(f.panel.CurrentParams().size == 30);
    const int signals_before = f.params_signals;

    TypeInBox(*size.box, "");                       // apagou tudo e deu Enter
    assert(size.box->text() == "30");
    assert(f.panel.CurrentParams().size == 30);

    TypeInBox(*size.box, "7", Qt::Key_Escape);      // digitou e desistiu
    assert(size.box->text() == "30");
    assert(f.panel.CurrentParams().size == 30);
    assert(!size.box->hasFocus());

    // Letras nem entram na caixa: sobra o número.
    TypeInBox(*size.box, "4b5");
    assert(f.panel.CurrentParams().size == 45);
    assert(f.params_signals == signals_before + 1);
}

void TestPercentRow() {
    std::cout << "[5] linha comum (densidade): o numero digitado e o valor do slider..." << std::endl;
    Fixture f(kPanelWidths[0]);
    const Row density = RowAt(f.panel, kDensityRow);

    TypeInBox(*density.box, "35");
    assert(density.slider->value() == 35);
    assert(std::abs(f.panel.CurrentParams().density - 35.0 / kDensityPercentMax) < 1e-9);
    assert(density.box->text() == "35");

    TypeInBox(*density.box, "500");                 // acima da faixa: fica no máximo
    assert(density.slider->value() == kDensityPercentMax);
    assert(density.box->text() == "100");

    const int signals_before = f.params_signals;
    TypeInBox(*density.box, "0100");                // o mesmo valor, escrito diferente
    assert(density.slider->value() == kDensityPercentMax);
    assert(density.box->text() == "100");
    assert(f.params_signals == signals_before);     // nada mudou: nenhum aviso
}

void TestBoxFollowsSliderAndTool() {
    std::cout << "[6] a caixa acompanha o slider e a troca de ferramenta..." << std::endl;
    Fixture f(kPanelWidths[1]);
    const Row size = RowAt(f.panel, kSizeRow);
    const Row density = RowAt(f.panel, kDensityRow);

    density.slider->setValue(42);
    assert(density.box->text() == "42");

    size.slider->setValue(ToolPanelWidget::BrushSizeToSlider(100));
    assert(f.panel.CurrentParams().size == 100);
    assert(size.box->text() == "100");

    TypeInBox(*size.box, "64");
    f.panel.SelectTool(ToolId::Eraser);
    QApplication::processEvents();
    const double eraser_size = f.panel.CurrentParams().size;
    assert(size.box->text().toDouble() == eraser_size);
    f.panel.SelectTool(ToolId::Pen);
    QApplication::processEvents();
    assert(f.panel.CurrentParams().size == 64);     // o tamanho digitado ficou com a Caneta
    assert(size.box->text() == "64");
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    TestParseNumber();
    TestTypeExactSize();
    TestSizeLimitsAndGrid();
    TestInvalidAndEscapeRestore();
    TestPercentRow();
    TestBoxFollowsSliderAndTool();

    std::cout << "[PASS] BrushValueTyping: all 6 checks passed." << std::endl;
    return 0;
}
