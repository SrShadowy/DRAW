#pragma once

#include <QObject>
#include <QKeyEvent>

class StartMain;

namespace Draw {

// Gerenciador centralizado e unificado de atalhos e despacho de teclas
class KeymapManager : public QObject {
    Q_OBJECT

public:
    explicit KeymapManager(StartMain* window, QObject* parent = nullptr);
    ~KeymapManager() override = default;

    // F48: executa a ação como se o atalho tivesse sido apertado (botão da caneta). Ações de menu
    // disparam a QAction. false = ação desconhecida ou indisponível agora.
    bool Trigger(const QString& action_key);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    StartMain* window_ = nullptr;
    bool HandleKeyPress(QKeyEvent* event);
};

} // namespace Draw
