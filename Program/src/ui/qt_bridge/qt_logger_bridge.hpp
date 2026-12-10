#pragma once

namespace Draw {

// Ponte Qt opcional para encaminhar logs do Qt e diretório AppDataLocation ao Logger da engine.
class QtLoggerBridge {
public:
    static void Install();
};

} // namespace Draw
