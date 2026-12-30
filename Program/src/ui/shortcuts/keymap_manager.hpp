#pragma once

#include <QObject>
#include <QKeyEvent>
#include <cstdint>

class QAction;
class StartMain;

namespace Draw {

enum class ShortcutAction : uint16_t;

// Gerenciador centralizado e unificado de atalhos e despacho de teclas
class KeymapManager : public QObject {
    Q_OBJECT

public:
    explicit KeymapManager(StartMain* window, QObject* parent = nullptr);
    ~KeymapManager() override = default;

    // F48: executa a ação como se o atalho tivesse sido apertado (botão da caneta). Ações de menu
    // disparam a QAction. false = ação desconhecida ou indisponível agora.
    bool Trigger(const QString& action_key);

    // O que a tecla (ou o item de menu) faz na janela dona de `canvas` não toca no documento: ferramenta,
    // pincel, cor, vista, ou letra num campo de texto. Na dúvida, false.
    [[nodiscard]] static bool KeyLeavesDocumentAlone(const QWidget& canvas, const QKeyEvent& event);
    [[nodiscard]] static bool ItemLeavesDocumentAlone(const QWidget& canvas, const QAction* item);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool TriggerAction(ShortcutAction action);
    StartMain* window_ = nullptr;
    bool HandleKeyPress(QKeyEvent* event);
};

} // namespace Draw
