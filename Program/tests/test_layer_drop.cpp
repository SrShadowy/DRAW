// Soltar uma camada na lista: entre duas pastas ela fica fora das duas, e cada faixa da linha cai onde a
// marca mostra. O gesto é o do usuário (evento de soltar na lista), não a função de mover.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/layers/layer_reorder_handler.hpp"
#include <QApplication>
#include <QDropEvent>
#include <QListWidget>
#include <QMimeData>
#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

using namespace Draw;

namespace {

// De cima para baixo: Solta, Cima[a1, a2], Baixo[b1], Fundo.
struct Rig {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(64, 64, 300.0);
    std::unique_ptr<LayerPanelWidget> panel;
    HistoryManager history;

    Rig() {
        canvas->GetLayer(0)->SetName("Fundo");
        Add("b1", LayerType::Raster);
        Add("Baixo", LayerType::Folder);
        Add("a2", LayerType::Raster);
        Add("a1", LayerType::Raster);
        Add("Cima", LayerType::Folder);
        Add("Solta", LayerType::Raster);
        Get("b1").SetParentFolderId(Get("Baixo").Id());
        Get("a1").SetParentFolderId(Get("Cima").Id());
        Get("a2").SetParentFolderId(Get("Cima").Id());
        panel = std::make_unique<LayerPanelWidget>(canvas);
        panel->SetHistoryManager(&history);
        panel->resize(300, 700);
        panel->show();
        QApplication::processEvents();
    }
    void Add(const char* name, LayerType type) {
        auto layer = std::make_shared<Layer>(name, type);
        layer->SetId(canvas->NextLayerId());
        canvas->InsertLayer(canvas->LayerCount(), layer);
    }
    Layer& Get(const std::string& name) {
        for (size_t i = 0; i < canvas->LayerCount(); ++i) {
            if (canvas->GetLayer(i)->Name() == name) {
                return *canvas->GetLayer(i);
            }
        }
        assert(false);
        return *canvas->GetLayer(0);
    }
    void Collapse(const std::string& name) {
        Get(name).SetCollapsed(true);
        panel->RefreshList();
        QApplication::processEvents();
    }
    // Solta `moved` na linha de `target`, a `part` da altura dela (0 = topo, 1 = base).
    void Drop(const std::string& moved, const std::string& target, double part) {
        QListWidget& list = *panel->GetListLayers();
        const int target_idx = canvas->FindLayerIndexById(Get(target).Id());
        for (int row = 0; row < list.count(); ++row) {
            if (list.item(row)->data(Qt::UserRole).toInt() == target_idx) {
                const QRect rect = list.visualItemRect(list.item(row));
                DropAt(moved, QPointF(rect.center().x(), rect.top() + part * (rect.height() - 1)));
                return;
            }
        }
        assert(false);
    }
    void DropAt(const std::string& moved, QPointF pos) {
        QMimeData mime;
        mime.setData("application/x-draw-layer",
                     QByteArray::number(canvas->FindLayerIndexById(Get(moved).Id())));
        QWidget* viewport = panel->GetListLayers()->viewport();
        QDragEnterEvent enter(pos.toPoint(), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &enter);   // sem ele o Qt não entrega o resto
        QDragMoveEvent move(pos.toPoint(), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
        QDropEvent drop(pos, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &drop);
        QApplication::processEvents();
    }
    // A pilha de cima para baixo, com a pasta de cada camada: "Solta Cima a1<Cima ...".
    std::string Stack() {
        std::string text;
        for (size_t i = canvas->LayerCount(); i > 0; --i) {
            const Layer& layer = *canvas->GetLayer(i - 1);
            text += (text.empty() ? "" : " ") + layer.Name();
            if (const Layer* parent = canvas->FindLayerById(layer.ParentFolderId())) {
                text += "<" + parent->Name();
            }
        }
        return text;
    }
    void Expect(const std::string& expected) {
        const std::string stack = Stack();
        std::cout << "    " << stack << std::endl;
        assert(stack == expected);
    }
};

const std::string kBetween = "Cima a1<Cima a2<Cima Solta Baixo b1<Baixo Fundo";

void TestBetweenFolders() {
    std::cout << "[1] entre duas pastas: fora das duas, pela base da de cima ou pelo topo da de baixo" << std::endl;
    for (const auto& [target, part] : {std::pair{"a2", 0.9}, {"Baixo", 0.05}, {"Baixo", 0.2}}) {
        Rig r;
        r.Drop("Solta", target, part);
        r.Expect(kBetween);
    }
    Rig closed;   // as duas recolhidas: a de cima continua recolhida
    closed.Collapse("Cima");
    closed.Collapse("Baixo");
    closed.Drop("Solta", "Cima", 0.9);
    closed.Expect(kBetween);
    assert(closed.Get("Cima").IsCollapsed());
}

void TestInsideFolder() {
    std::cout << "[2] o resto da linha continua entrando na pasta" << std::endl;
    Rig last;
    last.Drop("Solta", "a2", 0.6);
    last.Expect("Cima a1<Cima a2<Cima Solta<Cima Baixo b1<Baixo Fundo");
    Rig middle;
    middle.Drop("Solta", "a1", 0.9);   // há outra da pasta embaixo: não é a borda dela
    middle.Expect("Cima a1<Cima Solta<Cima a2<Cima Baixo b1<Baixo Fundo");
    Rig folder;
    folder.Collapse("Cima");
    folder.Drop("Solta", "Cima", 0.5);
    folder.Expect("Cima Solta<Cima a1<Cima a2<Cima Baixo b1<Baixo Fundo");
    assert(!folder.Get("Cima").IsCollapsed());
}

void TestLeavingFolder() {
    std::cout << "[3] sair da pasta: na base da própria linha, e no vazio debaixo da lista" << std::endl;
    Rig own;
    own.Drop("a2", "a2", 0.9);
    own.Expect("Solta Cima a1<Cima a2 Baixo b1<Baixo Fundo");
    Rig empty;
    empty.DropAt("a1", QPointF(60, empty.panel->GetListLayers()->viewport()->height() - 2));
    empty.Expect("Solta Cima a2<Cima Baixo b1<Baixo Fundo a1");
}

void TestNestedFolders() {
    std::cout << "[4] pasta dentro de pasta: a borda sai até o nível da linha de baixo" << std::endl;
    Rig r;
    r.Get("Baixo").SetParentFolderId(r.Get("Cima").Id());
    r.panel->RefreshList();
    QApplication::processEvents();
    r.Drop("Solta", "a2", 0.9);   // embaixo está Baixo, irmã de a2: segue dentro de Cima
    r.Expect("Cima a1<Cima a2<Cima Solta<Cima Baixo<Cima b1<Baixo Fundo");
    r.Drop("Solta", "b1", 0.9);   // embaixo está Fundo, fora de tudo
    r.Expect("Cima a1<Cima a2<Cima Baixo<Cima b1<Baixo Solta Fundo");
    r.Drop("Cima", "b1", 0.6);    // pasta não entra em si mesma
    r.Expect("Cima a1<Cima a2<Cima Baixo<Cima b1<Baixo Solta Fundo");
}

void TestSeveralLayers() {
    std::cout << "[5] várias marcadas vão juntas, na mesma ordem" << std::endl;
    Rig r;
    r.canvas->SetActiveLayerIndex(static_cast<size_t>(r.canvas->FindLayerIndexById(r.Get("Solta").Id())));
    r.panel->SelectionState().SelectSingle(r.Get("Solta").Id());
    r.panel->SelectionState().ToggleCtrl(r.Get("Fundo").Id(), r.Get("Solta").Id());
    r.Drop("Solta", "a2", 0.9);
    r.Expect("Cima a1<Cima a2<Cima Solta Fundo Baixo b1<Baixo");
}

void TestWholeFolder() {
    std::cout << "[6] a pasta leva o que tem dentro e para onde foi solta" << std::endl;
    Rig r;
    r.Drop("Cima", "Baixo", 0.5);   // subpasta
    r.Expect("Solta Baixo Cima<Baixo a1<Cima a2<Cima b1<Baixo Fundo");
    r.Drop("Baixo", "Solta", 0.1);
    r.Expect("Baixo Cima<Baixo a1<Cima a2<Cima b1<Baixo Solta Fundo");
    r.Drop("Baixo", "Fundo", 0.9);
    r.Expect("Solta Fundo Baixo Cima<Baixo a1<Cima a2<Cima b1<Baixo");

    Rig arrows;   // pelos botões, uma vizinha por vez
    const std::string start = arrows.Stack();
    const auto activate = [&](const char* name) {
        const int idx = arrows.canvas->FindLayerIndexById(arrows.Get(name).Id());
        arrows.canvas->SetActiveLayerIndex(static_cast<size_t>(idx));
        arrows.panel->SelectionState().SelectSingle(arrows.Get(name).Id());
    };
    activate("Cima");
    LayerReorderHandler::MoveUp(*arrows.panel, *arrows.canvas, &arrows.history);
    arrows.Expect("Cima a1<Cima a2<Cima Solta Baixo b1<Baixo Fundo");
    LayerReorderHandler::MoveDown(*arrows.panel, *arrows.canvas, &arrows.history);
    arrows.Expect(start);
}

void TestUndo() {
    std::cout << "[7] desfazer devolve o lugar e a pasta, num passo só; refazer repete" << std::endl;
    for (const auto& [moved, target, part] : {std::tuple{"Solta", "a2", 0.6}, {"a2", "a2", 0.9}, {"Cima", "Fundo", 0.9},
                                              {"a1", "Baixo", 0.5}, {"Cima", "Baixo", 0.5}}) {
        Rig r;
        const std::string before = r.Stack();
        r.Drop(moved, target, part);
        const std::string after = r.Stack();
        assert(after != before && r.history.CanUndo());
        r.history.Undo(*r.canvas);
        assert(r.Stack() == before && !r.history.CanUndo());
        r.history.Redo(*r.canvas);
        assert(r.Stack() == after);
    }
    Rig same;   // soltou onde já estava: nada a desfazer
    same.Drop("Solta", "Solta", 0.2);
    assert(!same.history.CanUndo());
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestBetweenFolders();
    TestInsideFolder();
    TestLeavingFolder();
    TestNestedFolders();
    TestSeveralLayers();
    TestWholeFolder();
    TestUndo();
    std::cout << "LayerDrop: todos os testes passaram." << std::endl;
    return 0;
}
