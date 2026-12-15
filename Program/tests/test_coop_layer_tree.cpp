// F14/C3a — estrutura de camadas e pastas do Draw Coop sem rede (ficha 16 §6b/§6c).
// O "convidado" faz a operacao no proprio canvas com as mesmas funcoes de nucleo que a UI usa,
// manda a diferenca; o "Host" valida pelas regras e aplica. Criterio: Host e convidado terminam
// com a MESMA estrutura (ordem, pastas, propriedades), ou o pedido e recusado inteiro.

#include "core/canvas/canvas.hpp"
#include "net/coop_layer_tree.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <string>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr uint16_t kHost = 0;
constexpr uint16_t kAna = 1;
constexpr uint16_t kBia = 2;

// Documento: [fundo] Papel(host) | Pasta Host(host){ Sombra(host) } | Ana 1 | Ana 2 | Bia 1 | Tinta(host)
struct Room {
    Canvas host{400, 300, 300.0};
    std::map<int32_t, uint16_t> owners;
    RoomMode mode = RoomMode::PerLayer;

    Room() {
        host.GetLayer(0)->SetName("Papel");
        owners[host.GetLayer(0)->Id()] = kHost;
        const int32_t folder = Add("Pasta Host", LayerType::Folder, kHost);
        Add("Sombra", LayerType::Raster, kHost, folder);
        Add("Ana 1", LayerType::Raster, kAna);
        Add("Ana 2", LayerType::Raster, kAna);
        Add("Bia 1", LayerType::Raster, kBia);
        Add("Tinta", LayerType::Raster, kHost);
    }
    int32_t Add(const std::string& name, LayerType type, uint16_t owner, int32_t parent = kRootFolderId) {
        LayerPtr layer = host.AddLayer(name, type);
        layer->SetParentFolderId(parent);
        owners[layer->Id()] = owner;
        return layer->Id();
    }
    int32_t Id(const std::string& name) const {
        for (const LayerNode& n : CaptureTree(host)) {
            if (n.name == name) {
                return n.id;
            }
        }
        return -1;
    }
    CanEditFn CanEdit(uint16_t peer) const {
        return [this, peer](int32_t id) {
            const auto it = owners.find(id);
            const uint16_t owner = (it == owners.end()) ? kHost : it->second;
            if (peer == kHost || mode == RoomMode::Free) {
                return true;
            }
            return mode == RoomMode::PerLayer && owner == peer;
        };
    }
    // Copia do documento como o convidado a ve (mesma estrutura).
    std::unique_ptr<Canvas> GuestCopy() const {
        auto guest = std::make_unique<Canvas>(400, 300, 300.0);
        assert(ApplyTree(*guest, CaptureTree(host)));
        return guest;
    }
    // Convidado fez `op` na propria copia; o Host valida e aplica. Devolve o motivo da recusa.
    std::optional<RejectedReason> GuestDoes(uint16_t peer, const std::function<void(Canvas&)>& op) {
        auto guest = GuestCopy();
        const LayerTree before = CaptureTree(*guest);
        op(*guest);
        const LayerEditRequestMsg request = *DecodeLayerEditRequest(Encode(DiffTree(before, CaptureTree(*guest), CanEdit(peer))));
        const bool can_create = peer == kHost || mode != RoomMode::HostOnly;
        const auto rejection = ValidateLayerEdits(host, request, CanEdit(peer), can_create);
        if (rejection) {
            return rejection;
        }
        for (int32_t id : ApplyLayerEdits(host, request, [this]() { return host.NextLayerId(); })) {
            owners[id] = peer;
        }
        // Mesma forma (nomes no lugar dos ids: pasta nova tem id diferente no Host).
        assert(Shape(host) == Shape(*guest));
        return std::nullopt;
    }
    static std::string Shape(const Canvas& c) {
        std::map<int32_t, std::string> name;
        for (const LayerNode& n : CaptureTree(c)) {
            name[n.id] = n.name;
        }
        std::string s;
        for (const LayerNode& n : CaptureTree(c)) {
            s += n.name + "<" + (n.parent ? name[n.parent] : "") + ">" + std::to_string(n.opacity) +
                 (n.visible ? "v" : "h") + std::to_string(static_cast<int>(n.blend)) + "|";
        }
        return s;
    }
};

void MoveById(Canvas& c, int32_t id, int to) {
    c.MoveLayer(static_cast<size_t>(c.FindLayerIndexById(id)), static_cast<size_t>(to));
}

} // namespace

static void TestWireAndApply() {
    std::cout << "[1] Fio e aplicacao: arvore vai e volta; replica converge e guarda o 'recolhido' local..." << std::endl;
    Room room;
    room.host.FindLayerById(room.Id("Sombra"))->SetOpacity(0.4f);
    room.host.FindLayerById(room.Id("Ana 1"))->SetBlendMode(BlendMode::Multiply);
    const LayerTreeMsg msg{7, CaptureTree(room.host)};
    const auto back = DecodeLayerTree(Encode(msg));
    assert(back && back->seq == 7 && back->nodes == msg.nodes);

    auto guest = room.GuestCopy();
    guest->FindLayerById(room.Id("Pasta Host"))->SetCollapsed(true);
    guest->SetActiveLayerIndex(static_cast<size_t>(guest->FindLayerIndexById(room.Id("Ana 2"))));
    MoveById(room.host, room.Id("Tinta"), 1);
    room.host.RemoveLayer(static_cast<size_t>(room.host.FindLayerIndexById(room.Id("Bia 1"))));
    room.host.FindLayerById(room.Id("Ana 2"))->SetName("Ana dois");
    bool changed = false;
    assert(ApplyTree(*guest, CaptureTree(room.host), &changed) && changed);
    assert(CaptureTree(*guest) == CaptureTree(room.host));
    assert(guest->FindLayerById(room.Id("Pasta Host"))->IsCollapsed());
    assert(guest->ActiveLayer()->Name() == "Ana dois");
    assert(ApplyTree(*guest, CaptureTree(room.host), &changed) && !changed);

    // Arvores incoerentes sao recusadas sem tocar no canvas.
    LayerTree cyclic = CaptureTree(room.host);
    cyclic[1].parent = cyclic[1].id;
    assert(!ApplyTree(*guest, cyclic));
    LayerTree orphan = CaptureTree(room.host);
    orphan[0].parent = 9999;
    assert(!ApplyTree(*guest, orphan));
    assert(CaptureTree(*guest) == CaptureTree(room.host));
    Bytes bad = Encode(msg);
    bad[16] = 99;   // tipo de camada invalido no primeiro no (seq 8 + contagem 4 + id 4)
    assert(!DecodeLayerTree(bad));
    assert(!DecodeLayerTree(Encode(LayerTreeMsg{1, {}})));
}

static void TestPerLayerRules() {
    std::cout << "[2] Cada um nas suas camadas: o que a Ana pode e o que e recusado..." << std::endl;
    Room room;
    const int32_t ana1 = room.Id("Ana 1");
    const int32_t ana2 = room.Id("Ana 2");
    const int32_t tinta = room.Id("Tinta");
    assert(!room.GuestDoes(kAna, [&](Canvas& c) {
        c.FindLayerById(ana1)->SetName("Ana linha");
        c.FindLayerById(ana1)->SetOpacity(0.5f);
        c.FindLayerById(ana2)->SetVisible(false);
    }));
    std::cout << "  propriedades das proprias camadas: aceito" << std::endl;
    assert(room.GuestDoes(kAna, [&](Canvas& c) { c.FindLayerById(tinta)->SetName("Roubei"); }) ==
           RejectedReason::NotAllowed);
    std::cout << "  renomear camada do anfitriao: recusado" << std::endl;
    // Sobe a propria camada uma posicao: troca com a da Bia, que nao pode andar.
    assert(!room.GuestDoes(kAna, [&](Canvas& c) { MoveById(c, ana2, c.FindLayerIndexById(room.Id("Bia 1"))); }));
    std::cout << "  subir a propria camada passando pela da Bia: aceito" << std::endl;
    assert(room.GuestDoes(kAna, [&](Canvas& c) { MoveById(c, tinta, 0); }) == RejectedReason::NotAllowed);
    std::cout << "  mover a camada do anfitriao: recusado" << std::endl;
}

static void TestFolders() {
    std::cout << "[3] Pastas: agrupar, por na pasta alheia, mover pasta com filha alheia, remover..." << std::endl;
    Room room;
    const int32_t ana1 = room.Id("Ana 1");
    const int32_t ana2 = room.Id("Ana 2");
    const int32_t bia = room.Id("Bia 1");
    const int32_t host_folder = room.Id("Pasta Host");
    // Agrupar as duas camadas da Ana numa pasta nova (como Ctrl+G com duas selecionadas).
    assert(!room.GuestDoes(kAna, [&](Canvas& c) {
        LayerPtr folder = c.AddLayer("Pasta Ana", LayerType::Folder);
        c.FindLayerById(ana1)->SetParentFolderId(folder->Id());
        c.FindLayerById(ana2)->SetParentFolderId(folder->Id());
    }));
    const int32_t ana_folder = room.Id("Pasta Ana");
    assert(ana_folder > 0 && room.owners[ana_folder] == kAna);
    std::cout << "  pasta nova com as camadas da Ana: aceito, dona = Ana" << std::endl;
    assert(!room.GuestDoes(kAna, [&](Canvas& c) { c.FindLayerById(ana2)->SetParentFolderId(host_folder); }));
    std::cout << "  por a propria camada na pasta do anfitriao: aceito" << std::endl;
    assert(room.GuestDoes(kBia, [&](Canvas& c) { c.FindLayerById(ana1)->SetParentFolderId(0); }) ==
           RejectedReason::NotAllowed);
    std::cout << "  Bia tirar camada da Ana da pasta: recusado" << std::endl;
    // A Bia poe a camada dela na pasta da Ana; a Ana move a pasta (com a filha da Bia) para o fundo.
    assert(!room.GuestDoes(kBia, [&](Canvas& c) { c.FindLayerById(bia)->SetParentFolderId(ana_folder); }));
    assert(!room.GuestDoes(kAna, [&](Canvas& c) { MoveById(c, ana_folder, 1); }));
    std::cout << "  mover a propria pasta levando a camada da Bia junto: aceito" << std::endl;
    assert(room.GuestDoes(kAna, [&](Canvas& c) {
        c.RemoveLayer(static_cast<size_t>(c.FindLayerIndexById(ana_folder)));
    }) == RejectedReason::NotAllowed);
    std::cout << "  remover a pasta com a camada da Bia dentro: recusado" << std::endl;
    assert(!room.GuestDoes(kBia, [&](Canvas& c) { c.FindLayerById(bia)->SetParentFolderId(0); }));
    assert(!room.GuestDoes(kAna, [&](Canvas& c) {
        c.RemoveLayer(static_cast<size_t>(c.FindLayerIndexById(ana_folder)));
    }));
    std::cout << "  depois que a Bia tira a dela, remover a pasta: aceito" << std::endl;
    // Ciclo: a pasta do anfitriao dentro de uma pasta que esta dentro dela.
    room.mode = RoomMode::Free;
    assert(room.GuestDoes(kAna, [&](Canvas& c) {
        LayerPtr inner = c.AddLayer("Dentro", LayerType::Folder);
        inner->SetParentFolderId(host_folder);
        c.FindLayerById(host_folder)->SetParentFolderId(inner->Id());
    }) == RejectedReason::Invalid);
    std::cout << "  pasta dentro de si mesma (ciclo): recusado" << std::endl;
}

static void TestModes() {
    std::cout << "[4] Livre e So o anfitriao..." << std::endl;
    Room room;
    room.mode = RoomMode::Free;
    assert(!room.GuestDoes(kAna, [&](Canvas& c) {
        MoveById(c, room.Id("Tinta"), 0);
        c.FindLayerById(room.Id("Papel"))->SetBlendMode(BlendMode::Screen);
    }));
    std::cout << "  Livre: mover/editar camada do anfitriao: aceito" << std::endl;
    room.mode = RoomMode::HostOnly;
    assert(room.GuestDoes(kAna, [&](Canvas& c) { c.FindLayerById(room.Id("Ana 1"))->SetName("x"); }) ==
           RejectedReason::NotAllowed);
    assert(room.GuestDoes(kAna, [&](Canvas& c) { c.AddLayer("P", LayerType::Folder); }) ==
           RejectedReason::NotAllowed);
    std::cout << "  So o anfitriao: nem nas proprias, nem pasta nova" << std::endl;
}

static void TestStaleRequest() {
    std::cout << "[5] Pedido baseado em estado velho: aplica sem desarrumar quem nao podia andar..." << std::endl;
    Room room;
    auto guest = room.GuestCopy();
    const LayerTree before = CaptureTree(*guest);
    MoveById(*guest, room.Id("Ana 1"), static_cast<int>(guest->LayerCount()) - 1);   // Ana sobe a dela ao topo
    const LayerEditRequestMsg request = DiffTree(before, CaptureTree(*guest), room.CanEdit(kAna));
    room.Add("Nova do anfitriao", LayerType::Raster, kHost);   // enquanto o pedido viajava
    assert(!ValidateLayerEdits(room.host, request, room.CanEdit(kAna), true));
    ApplyLayerEdits(room.host, request, [&]() { return room.host.NextLayerId(); });
    const LayerTree after = CaptureTree(room.host);
    assert(after[after.size() - 2].name == "Ana 1" || after.back().name == "Ana 1");
    std::cout << "  'Ana 1' foi ao topo; a camada nova do anfitriao ficou" << std::endl;
}

int main(int, char**) {
    TestWireAndApply();
    TestPerLayerRules();
    TestFolders();
    TestModes();
    TestStaleRequest();
    std::cout << "CoopLayerTree: todos os testes passaram." << std::endl;
    return 0;
}
