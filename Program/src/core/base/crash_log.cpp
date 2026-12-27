#include "crash_log.hpp"
#include "crash_report.hpp"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <new>

namespace Draw {

namespace CrashReport {

namespace {

constexpr std::size_t kBufferBytes = 8192;

std::filesystem::path log_path;
char buffer[kBufferBytes];
std::size_t buffer_size = 0;
std::atomic_flag reported = ATOMIC_FLAG_INIT;

} // namespace

void SetFile(const std::filesystem::path& path) { log_path = path; }

const std::filesystem::path& File() noexcept { return log_path; }

bool Begin() noexcept {
    if (reported.test_and_set()) {
        return false;
    }
    AppendTimestamp();
    Append(" [FATAL] [Crash] O DRAW caiu: ");
    return true;
}

void Append(const char* format, ...) noexcept {
    va_list args;
    va_start(args, format);
    const int written = std::vsnprintf(buffer + buffer_size, kBufferBytes - buffer_size, format, args);
    va_end(args);
    if (written > 0) {
        buffer_size = std::min(buffer_size + static_cast<std::size_t>(written), kBufferBytes - 1);
    }
}

void Flush() noexcept {
    AppendToFile(buffer, buffer_size);
    buffer_size = 0;
}

#if !defined(_WIN32)

void InstallSystemHandler() noexcept {}

void RearmSystemHandler() {}

void AppendTimestamp() noexcept {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    Append("[%04d-%02d-%02d %02d:%02d:%02d.000]", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
           local.tm_hour, local.tm_min, local.tm_sec);
}

void AppendToFile(const char* text, std::size_t size) noexcept {
    if (std::FILE* file = std::fopen(log_path.c_str(), "ab")) {
        std::fwrite(text, 1, size, file);
        std::fclose(file);
    }
}

void WriteDetails() noexcept {}

#endif

} // namespace CrashReport

namespace {

std::terminate_handler previous_terminate = nullptr;

void AppendCurrentException() noexcept {
    const std::exception_ptr current = std::current_exception();
    if (!current) {
        CrashReport::Append("std::terminate sem exceção");
        return;
    }
    try {
        std::rethrow_exception(current);
    } catch (const std::bad_alloc&) {
        CrashReport::Append("faltou memória (std::bad_alloc)");
    } catch (const std::exception& error) {
        CrashReport::Append("exceção não tratada: %s", error.what());
    } catch (...) {
        CrashReport::Append("exceção não tratada de tipo desconhecido");
    }
}

void FinishReport() noexcept {
    CrashReport::Append("\n");
    CrashReport::Flush();
    CrashReport::WriteDetails();
}

[[noreturn]] void OnTerminate() {
    if (CrashReport::Begin()) {
        AppendCurrentException();
        FinishReport();
    }
    if (previous_terminate) {
        previous_terminate();
    }
    std::abort();
}

// Ao voltar daqui o abort continua e encerra o processo, como sem este registro.
void OnAbort(int) {
    if (CrashReport::Begin()) {
        CrashReport::Append("abort (erro fatal do Qt, assert ou biblioteca)");
        FinishReport();
    }
}

} // namespace

void InstallCrashLog(const std::string& log_file_path) {
    CrashReport::SetFile(std::u8string(log_file_path.begin(), log_file_path.end()));
    previous_terminate = std::set_terminate(OnTerminate);
    std::signal(SIGABRT, OnAbort);
    CrashReport::InstallSystemHandler();
}

void RearmCrashLog() { CrashReport::RearmSystemHandler(); }

} // namespace Draw
