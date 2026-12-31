#pragma once

// O que está sendo editado: a interface, o desfazer e a seleção. Abas, inspetor e tela só leem daqui
// e mudam por Edit; quem ouve `changed` redesenha.

#include "../interface/interface_spec.hpp"
#include <QObject>
#include <functional>
#include <vector>

namespace Draw::Creator {

using Draw::Zones::InterfaceSpec;
using Draw::Zones::ZoneId;

class Model : public QObject {
    Q_OBJECT

public:
    explicit Model(QObject* parent = nullptr);

    [[nodiscard]] const InterfaceSpec& Spec() const noexcept { return spec_; }
    // Mexer numa de fábrica cria uma cópia do usuário. Mudança que não muda nada não vira passo.
    void Edit(const std::function<void(InterfaceSpec&)>& change);
    // Um arrasto de barra deslizante é UM passo de desfazer: de BeginGesture até EndGesture.
    void BeginGesture();
    void EndGesture();
    // A primeira da sessão: não há antes para onde desfazer.
    void Start(const InterfaceSpec& spec);
    // Troca de interface (galeria, arquivo): também dá para desfazer.
    void Open(const InterfaceSpec& spec);
    void Rename(const QString& name);

    [[nodiscard]] bool CanUndo() const noexcept { return !past_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !future_.empty(); }
    void Undo();
    void Redo();

    [[nodiscard]] ZoneId Zone() const noexcept { return zone_; }
    [[nodiscard]] const QString& Piece() const noexcept { return piece_; }
    void SelectZone(ZoneId zone);
    void SelectPiece(const QString& piece);

    // Edições com nome, usadas por mais de um lugar.
    void Place(const QString& piece, ZoneId zone, int at = -1);
    void RemovePiece(const QString& piece);
    void MoveInZone(const QString& piece, int step);
    // Onde a peça cabe melhor quando ninguém disse onde.
    [[nodiscard]] ZoneId HomeFor(const QString& piece) const;

signals:
    void changed();
    void selectionChanged();

private:
    void Commit(InterfaceSpec next);
    void FixSelection();

    InterfaceSpec spec_;
    std::vector<InterfaceSpec> past_;
    std::vector<InterfaceSpec> future_;
    bool in_gesture_ = false;
    bool gesture_saved_ = false;
    ZoneId zone_ = ZoneId::Top1;
    QString piece_;
};

} // namespace Draw::Creator
