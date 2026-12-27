#pragma once

class QString;
class QWidget;

namespace Draw {

// Enquanto existe, o Windows sabe que `window` está ocupada e mostra `reason` se o usuário mandar
// desligar, em vez de tratar o programa como travado. Nos outros sistemas não faz nada.
class ShutdownHold {
public:
    ShutdownHold(QWidget& window, const QString& reason);
    ~ShutdownHold();
    ShutdownHold(const ShutdownHold&) = delete;
    ShutdownHold& operator=(const ShutdownHold&) = delete;

private:
    void* native_window_ = nullptr;
};

} // namespace Draw
