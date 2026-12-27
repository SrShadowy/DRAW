// A queda do programa deixa o motivo no log (core/base/crash_log). O teste chama a si mesmo num
// processo à parte, que cai de propósito, e lê o que ficou no arquivo.
#include "../src/core/base/crash_log.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace {

constexpr const char* kFirstLine = "linha que ja estava no log\n";

#if defined(__GNUC__)
#define DRAW_TEST_NOINLINE __attribute__((noinline))
#else
#define DRAW_TEST_NOINLINE
#endif

// Nome procurado na pilha registrada.
DRAW_TEST_NOINLINE void WriteToNowhere() {
    volatile int* volatile nowhere = nullptr;
    *nowhere = 1;
}

#if defined(_WIN32)
constexpr DWORD kHeapCorruption = 0xC0000374;

LONG WINAPI SilentFilter(EXCEPTION_POINTERS*) { return EXCEPTION_EXECUTE_HANDLER; }

DRAW_TEST_NOINLINE int FillStack(int depth) {
    if (depth < 0) {
        return 0;   // nunca: sem uma saída o compilador avisa
    }
    volatile char block[4096];
    block[0] = static_cast<char>(depth);
    return FillStack(depth + 1) + block[0];
}
#endif

[[noreturn]] void CrashAs(const std::string& kind) {
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);   // sem janela de erro no meio da suíte
#endif
    if (kind == "excecao") {
        throw std::runtime_error("motivo de teste");
    }
    if (kind == "memoria") {
        throw std::bad_alloc();
    }
    if (kind == "acesso") {
        WriteToNowhere();
    }
#if defined(_WIN32)
    if (kind == "pilha") {
        FillStack(0);
    }
    if (kind == "pilha_segundo_plano") {
        std::thread([] { FillStack(0); }).join();
    }
    if (kind == "heap") {
        SetUnhandledExceptionFilter(SilentFilter);   // só o aviso que vem antes de todos pode pegar
        RaiseException(kHeapCorruption, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    }
    if (kind == "trocado") {
        SetUnhandledExceptionFilter(SilentFilter);   // como um driver que põe o dele no lugar
        Draw::RearmCrashLog();
        WriteToNowhere();
    }
#endif
    std::abort();
}

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

std::string LogAfterCrash(const std::string& self, const std::filesystem::path& folder, const std::string& kind) {
    const std::filesystem::path log = folder / (kind + ".log");
    std::ofstream(log, std::ios::binary) << kFirstLine;
    std::string command = "\"" + self + "\" CrashLog " + kind + " \"" + log.string() + "\"";
#if defined(_WIN32)
    command = "\"" + command + "\"";   // o cmd tira o primeiro e o último par de aspas
#endif
    const int code = std::system(command.c_str());
    assert(code != 0 && "o processo tinha de cair");
    const std::string text = ReadAll(log);
    std::cout << "--- " << kind << "\n" << text;
    assert(text.rfind(kFirstLine, 0) == 0 && "o log anterior tem de continuar la");
    const size_t first = text.find("[FATAL] [Crash]");
    assert(first != std::string::npos);
    assert(text.find("[FATAL] [Crash]", first + 1) == std::string::npos && "uma queda, um registro");
    return text;
}

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

} // namespace

int main(int argc, char** argv) {
    if (argc == 3) {
        Draw::InstallCrashLog(argv[2]);
        CrashAs(argv[1]);
    }
    const std::string self = argv[0];
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "draw_crash_log_ção";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    const std::string thrown = LogAfterCrash(self, folder, "excecao");
    assert(Has(thrown, "motivo de teste"));
    assert(Has(LogAfterCrash(self, folder, "memoria"), "std::bad_alloc"));
    assert(Has(LogAfterCrash(self, folder, "abort"), "abort"));
#if defined(_WIN32)
    const std::string access = LogAfterCrash(self, folder, "acesso");
    assert(Has(access, "0xc0000005"));
    assert(Has(access, "test_suite_engine.exe+0x"));
    assert(Has(access, "escrevendo no endereço 0x0"));
    assert(Has(access, "memória:") && Has(access, "registradores:") && Has(access, "módulos carregados"));
    assert(Has(access, "fim do registro da queda") && Has(thrown, "fim do registro da queda"));
    const std::string stack = LogAfterCrash(self, folder, "pilha");
    assert(Has(stack, "pilha esgotada") && Has(stack, "fim do registro da queda"));
#if defined(__GNUC__)
    assert(Has(stack, "FillStack(int)"));
#endif
    const std::string background = LogAfterCrash(self, folder, "pilha_segundo_plano");
    assert(Has(background, "pilha esgotada") && Has(background, "de segundo plano"));
    assert(Has(background, "fim do registro da queda"));
    assert(Has(LogAfterCrash(self, folder, "heap"), "memória corrompida"));
    assert(Has(LogAfterCrash(self, folder, "trocado"), "0xc0000005"));
#if defined(__GNUC__)
    const size_t top = access.find("    #0 ");
    assert(top != std::string::npos);
    assert(access.substr(top, access.find('\n', top) - top).find("WriteToNowhere()") != std::string::npos);
    assert(Has(thrown, "main"));   // a pilha da exceção sobe até quem a lançou
#endif
#endif

    std::filesystem::remove_all(folder);
    std::cout << "CrashLog: ok\n";
    return 0;
}
