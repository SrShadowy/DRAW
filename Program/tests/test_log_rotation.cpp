// Cada abertura do programa tem o seu draw.log; os três anteriores ficam em .1, .2 e .3. O que outra
// classe acrescenta ao arquivo aberto (o registro de queda) não pode ser coberto pelo Logger.
#include "../src/core/base/logger.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

bool Has(const std::filesystem::path& path, const std::string& text) {
    return ReadAll(path).find(text) != std::string::npos;
}

void OpenAndClose(const std::string& log, const std::string& message) {
    Draw::Logger::Instance().Initialize(log);
    Draw::Logger::Instance().Log(Draw::LogLevel::Info, "Teste", message);
    Draw::Logger::Instance().Shutdown();
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "draw_log_rotation_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    const std::string log = (folder / "draw.log").string();

    for (int i = 1; i <= 5; ++i) {
        OpenAndClose(log, "abertura " + std::to_string(i));
    }
    assert(Draw::Logger::Instance().GetPreviousLogFilePath() == log + ".1");
    assert(Has(log, "abertura 5") && !Has(log, "abertura 4"));
    assert(Has(log + ".1", "abertura 4"));
    assert(Has(log + ".2", "abertura 3"));
    assert(Has(log + ".3", "abertura 2"));
    assert(!std::filesystem::exists(log + ".4") && !std::filesystem::exists(log + ".rotating"));

    // Alguém escreve no fim do arquivo por fora, com o Logger aberto, e o Logger escreve depois.
    Draw::Logger::Instance().Initialize(log);
    Draw::Logger::Instance().Log(Draw::LogLevel::Info, "Teste", std::string_view("antes"));
    Draw::Logger::Instance().Flush();
    std::ofstream(log, std::ios::binary | std::ios::app) << "registro de fora\n";
    Draw::Logger::Instance().Log(Draw::LogLevel::Info, "Teste", std::string_view("depois"));
    Draw::Logger::Instance().Shutdown();
    assert(Has(log, "antes") && Has(log, "registro de fora") && Has(log, "depois"));

    std::filesystem::remove_all(folder);
    std::cout << "LogRotation: OK\n";
    return 0;
}
