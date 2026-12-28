// O registro de queda no Windows: exceções do sistema, pilha com nomes, registradores, memória e módulos.
#include "crash_report.hpp"
#include "crash_symbols_windows.hpp"
#include "logger.hpp"

#include <algorithm>
#include <cstdint>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

namespace Draw::CrashReport {

namespace {

constexpr double kBytesPerMegabyte = 1024.0 * 1024.0;
constexpr DWORD kMaxStackFrames = 62;
constexpr int kMaxSavedValues = 3;
constexpr DWORD kMaxModules = 512;
constexpr DWORD kModulePathChars = 512;
constexpr int kMaxNameChars = 400;            // nome de template pode ter milhares de letras
constexpr DWORD kHeapCorruptionCode = 0xC0000374;
// Pilha guardada para o aviso ser chamado quando a queda foi justamente por falta dela.
constexpr ULONG kReservedStackBytes = 64 * 1024;
constexpr SIZE_T kReportThreadStackBytes = 256 * 1024;
constexpr DWORD kLongestReportMs = 10'000;
constexpr DWORD kGccThrowCode = 0x20474343;   // "throw" do GCC visto como exceção do Windows

constexpr DWORD kMsvcThrowCode = 0xE06D7363;  // o mesmo, do Visual C++

LPTOP_LEVEL_EXCEPTION_FILTER previous_filter = nullptr;
DWORD main_thread = 0;
DWORD crashed_thread = 0;
EXCEPTION_POINTERS* pending_report = nullptr;   // para a thread de prontidão
HANDLE report_wanted = nullptr;
HANDLE report_done = nullptr;
wchar_t module_path[kModulePathChars];
uintptr_t stack_frames[kMaxStackFrames];
HMODULE modules[kMaxModules];
CONTEXT crash_context;
bool has_crash_context = false;

struct ModuleAddress {
    HMODULE module = nullptr;
    const wchar_t* name = nullptr;   // dentro de module_path
    uint32_t rva = 0;
};

const wchar_t* FileName(const wchar_t* path) noexcept {
    const wchar_t* name = path;
    for (const wchar_t* c = path; *c != L'\0'; ++c) {
        if (*c == L'\\') {
            name = c + 1;
        }
    }
    return name;
}

ModuleAddress Locate(uintptr_t address) noexcept {
    ModuleAddress found;
    constexpr DWORD kFlags =
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (GetModuleHandleExW(kFlags, reinterpret_cast<LPCWSTR>(address), &found.module) &&
        GetModuleFileNameW(found.module, module_path, kModulePathChars) != 0) {
        found.name = FileName(module_path);
        found.rva = static_cast<uint32_t>(address - reinterpret_cast<uintptr_t>(found.module));
    }
    return found;
}

// "modulo.dll+0x1234": o deslocamento não muda entre execuções, o endereço sim.
void AppendAddress(uintptr_t address) noexcept {
    const ModuleAddress at = Locate(address);
    if (at.name == nullptr) {
        Append("0x%llx (fora de qualquer módulo)", static_cast<unsigned long long>(address));
        return;
    }
    Append("%ls+0x%x", at.name, at.rva);
}

const char* ExceptionName(DWORD code) noexcept {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION: return "acesso inválido à memória";
        case EXCEPTION_IN_PAGE_ERROR: return "falha ao ler uma página do disco";
        case EXCEPTION_STACK_OVERFLOW: return "pilha esgotada";
        case EXCEPTION_ILLEGAL_INSTRUCTION: return "instrução que o processador não tem";
        case EXCEPTION_INT_DIVIDE_BY_ZERO: return "divisão por zero";
        case kHeapCorruptionCode: return "memória corrompida (o heap do Windows detectou)";
        case EXCEPTION_BREAKPOINT: return "ponto de parada";
        default: return "exceção do Windows";
    }
}

const char* AccessName(ULONG_PTR kind) noexcept {
    constexpr ULONG_PTR kRead = 0;
    constexpr ULONG_PTR kWrite = 1;
    if (kind == kRead) {
        return "lendo o";
    }
    return kind == kWrite ? "escrevendo no" : "executando o";
}

#if defined(__x86_64__) || defined(_M_X64)

// Sobe a pilha a partir do ponto da queda.
DWORD WalkStack() noexcept {
    CONTEXT context = crash_context;
    DWORD count = 0;
    while (count < kMaxStackFrames && context.Rip != 0) {
        stack_frames[count++] = context.Rip;
        const DWORD64 stack_before = context.Rsp;
        DWORD64 image_base = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image_base, nullptr);
        if (function != nullptr) {
            void* handler_data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context, &handler_data,
                             &frame, nullptr);
        } else {
            // Função sem quadro, ou chamada de um ponteiro inválido: a volta está no topo da pilha. A
            // rotina do MinGW que reserva pilha (onde ela se esgota) guarda dois valores antes dela.
            const auto* top = reinterpret_cast<const DWORD64*>(context.Rsp);
            int skipped = 0;
            while (skipped < kMaxSavedValues && Locate(top[skipped]).name == nullptr) {
                ++skipped;
            }
            skipped = skipped == kMaxSavedValues ? 0 : skipped;
            context.Rip = top[skipped];
            context.Rsp += (skipped + 1) * sizeof(DWORD64);
        }
        if (context.Rsp <= stack_before) {
            break;   // subir a pilha só aumenta o endereço: o contrário é sinal de que está estragada
        }
    }
    return count;
}

void WriteRegisters() noexcept {
    const CONTEXT& c = crash_context;
    const auto wide = [](DWORD64 value) { return static_cast<unsigned long long>(value); };
    Append("  registradores:\n");
    Append("    rip=%016llx rsp=%016llx rbp=%016llx flags=%08lx\n", wide(c.Rip), wide(c.Rsp), wide(c.Rbp), c.EFlags);
    Append("    rax=%016llx rbx=%016llx rcx=%016llx rdx=%016llx\n", wide(c.Rax), wide(c.Rbx), wide(c.Rcx), wide(c.Rdx));
    Append("    rsi=%016llx rdi=%016llx r8 =%016llx r9 =%016llx\n", wide(c.Rsi), wide(c.Rdi), wide(c.R8), wide(c.R9));
    Append("    r10=%016llx r11=%016llx r12=%016llx r13=%016llx\n", wide(c.R10), wide(c.R11), wide(c.R12), wide(c.R13));
    Append("    r14=%016llx r15=%016llx\n", wide(c.R14), wide(c.R15));
    Flush();
}

#else

DWORD WalkStack() noexcept {
    return CaptureStackBackTrace(0, kMaxStackFrames, reinterpret_cast<void**>(stack_frames), nullptr);
}

void WriteRegisters() noexcept {}

#endif

void WriteThreadAndMemory() noexcept {
    const DWORD thread = crashed_thread != 0 ? crashed_thread : GetCurrentThreadId();
    Append("  thread: %lu (%s)\n", thread, thread == main_thread ? "a da interface" : "de segundo plano");
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    PROCESS_MEMORY_COUNTERS process{};
    if (GlobalMemoryStatusEx(&memory) &&
        K32GetProcessMemoryInfo(GetCurrentProcess(), &process, sizeof(process))) {
        Append("  memória: %.0f MB livres de %.0f MB, %.0f MB ainda disponíveis com a paginação; "
               "o DRAW usa %.0f MB (máximo %.0f MB)\n",
               memory.ullAvailPhys / kBytesPerMegabyte, memory.ullTotalPhys / kBytesPerMegabyte,
               memory.ullAvailPageFile / kBytesPerMegabyte, process.PagefileUsage / kBytesPerMegabyte,
               process.PeakPagefileUsage / kBytesPerMegabyte);
    }
    Flush();
}

void WriteRawStack(DWORD count) noexcept {
    Append("  endereços:");
    for (DWORD i = 0; i < count; ++i) {
        Append(" ");
        AppendAddress(stack_frames[i]);
    }
    Append("\n");
    Flush();
}

void WriteNamedStack(DWORD count) noexcept {
    Append("  pilha (cada função foi chamada pela de baixo):\n");
    for (DWORD i = 0; i < count; ++i) {
        Append("    #%-2lu ", i);
        AppendAddress(stack_frames[i]);   // deixa em module_path o módulo deste endereço
        const ModuleAddress at = Locate(stack_frames[i]);
        if (at.name != nullptr) {
            // Fora do ponto da queda o endereço é o da volta, que pode já ser da função seguinte.
            const uint32_t back = (i > 0 && at.rva > 0) ? 1 : 0;
            const FunctionName function = FindFunction(module_path, at.rva - back);
            if (function.text != nullptr) {
                Append("  %.*s +0x%x", kMaxNameChars, function.text, function.offset + back);
            }
        }
        Append("\n");
        Flush();
    }
}

// Mostra também o que outros programas põem dentro do DRAW (overlay de jogo, gravador, antivírus).
void WriteModules() noexcept {
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &bytes)) {
        return;
    }
    const DWORD count = std::min<DWORD>(bytes / sizeof(HMODULE), kMaxModules);
    Append("  módulos carregados (%lu):\n", count);
    for (DWORD i = 0; i < count; ++i) {
        if (GetModuleFileNameW(modules[i], module_path, kModulePathChars) != 0) {
            Append("    %p %ls\n", static_cast<void*>(modules[i]), module_path);
            Flush();
        }
    }
}

void Report(EXCEPTION_POINTERS* info) noexcept {
    const EXCEPTION_RECORD& record = *info->ExceptionRecord;
    // O throw do C++ sem catch passa por aqui antes do terminate, que sabe dizer qual exceção era.
    if (record.ExceptionCode != kGccThrowCode && Begin()) {
        Append("%s (0x%08lx) em ", ExceptionName(record.ExceptionCode), record.ExceptionCode);
        AppendAddress(reinterpret_cast<uintptr_t>(record.ExceptionAddress));
        if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
            Append(", %s endereço 0x%llx", AccessName(record.ExceptionInformation[0]),
                   static_cast<unsigned long long>(record.ExceptionInformation[1]));
        }
        Append("\n");
        Flush();
        crash_context = *info->ContextRecord;
        has_crash_context = true;
        WriteDetails();
    }
}

// Fica parada a sessão inteira. Com a pilha esgotada, quem caiu não tem onde montar o registro: esta
// thread o escreve com a dela.
DWORD WINAPI ReportThread(void*) {
    WaitForSingleObject(report_wanted, INFINITE);
    Report(pending_report);
    SetEvent(report_done);
    return 0;
}

LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* info) {
    if (info->ExceptionRecord->ExceptionCode == kMsvcThrowCode && previous_filter) {
        // No Visual C++ é o aviso anterior, o da própria biblioteca, que chama o terminate: ele sabe
        // qual exceção era e não volta. Se voltar, fica ao menos o registro genérico abaixo.
        previous_filter(info);
    }
    Report(info);
    return previous_filter ? previous_filter(info) : EXCEPTION_CONTINUE_SEARCH;
}

// Chamado antes de qualquer tratador, para toda exceção. Só interessam as duas que podem não chegar ao
// aviso de cima; as outras podem ter quem as trate:
//  - corrupção de memória: o Windows encerra o programa logo depois dela;
//  - pilha esgotada: só a thread da interface tem pilha reservada para chegar lá.
LONG WINAPI OnAnyException(EXCEPTION_POINTERS* info) {
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW && report_done != nullptr) {
        crashed_thread = GetCurrentThreadId();
        pending_report = info;
        SetEvent(report_wanted);
        WaitForSingleObject(report_done, kLongestReportMs);
    } else if (code == kHeapCorruptionCode) {
        Report(info);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void InstallSystemHandler() noexcept {
    main_thread = GetCurrentThreadId();
    ULONG reserved_stack = kReservedStackBytes;
    SetThreadStackGuarantee(&reserved_stack);   // a thread da interface, que é quem chama
    report_wanted = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (const HANDLE thread = CreateThread(nullptr, kReportThreadStackBytes, ReportThread, nullptr, 0, nullptr)) {
        report_done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        CloseHandle(thread);
    }
    AddVectoredExceptionHandler(1, OnAnyException);
    previous_filter = SetUnhandledExceptionFilter(OnUnhandledException);
}

void RearmSystemHandler() {
    if (main_thread == 0) {
        return;   // o registro não foi instalado (testes, sondas)
    }
    // O aviso que estava no lugar não é encadeado: ele pode chamar o do DRAW de volta, sem fim.
    const LPTOP_LEVEL_EXCEPTION_FILTER found = SetUnhandledExceptionFilter(OnUnhandledException);
    static bool told = false;
    if (found == OnUnhandledException || told) {
        return;
    }
    told = true;
    const ModuleAddress owner = Locate(reinterpret_cast<uintptr_t>(found));
    const std::wstring name = owner.name != nullptr ? owner.name : L"desconhecido";
    LOG_WARN("Crash", "O registro de queda tinha sido desligado por outro módulo ({}) e foi religado",
             std::string(name.begin(), name.end()));
}

void AppendTimestamp() noexcept {
    SYSTEMTIME now;
    GetLocalTime(&now);
    Append("[%04d-%02d-%02d %02d:%02d:%02d.%03d]", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
           now.wSecond, now.wMilliseconds);
}

void AppendToFile(const char* text, std::size_t size) noexcept {
    const HANDLE file = CreateFileW(File().c_str(), FILE_APPEND_DATA,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(size), &written, nullptr);
    CloseHandle(file);
}

void WriteDetails() noexcept {
    if (!has_crash_context) {
        RtlCaptureContext(&crash_context);   // terminate e abort: a pilha ainda é a de quem falhou
    }
    WriteThreadAndMemory();
    WriteRegisters();
    const DWORD count = WalkStack();
    WriteRawStack(count);
    WriteModules();
    WriteNamedStack(count);
    Append("  fim do registro da queda\n");
    Flush();
}

} // namespace Draw::CrashReport
