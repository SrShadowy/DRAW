#pragma once

#include <string>
#include <string_view>
#include <chrono>
#include <vector>
#include <memory>
#include <format>
#include <functional>

namespace Draw {

enum class LogLevel : uint8_t {
    Trace = 0,
    Debug,
    Info,
    Warning,
    Error,
    Fatal
};

struct LogEntry {
    std::chrono::system_clock::time_point timestamp;
    LogLevel level;
    std::string tag;
    std::string message;
    uint32_t thread_id = 0;
};

class Logger {
public:
    static Logger& Instance();

    void Initialize(const std::string& log_file_path = "");
    void Shutdown();

    void SetLogLevel(LogLevel level) noexcept { min_level_ = level; }
    [[nodiscard]] LogLevel GetLogLevel() const noexcept { return min_level_; }

    void Log(LogLevel level, std::string_view tag, std::string_view message);
    void Log(LogLevel level, std::string_view tag, const char* message) {
        Log(level, tag, std::string_view(message ? message : ""));
    }

    template <typename... Args>
    void LogFmt(LogLevel level, std::string_view tag, std::format_string<Args...> fmt, Args&&... args) {
        if (level < min_level_) {
            return;
        }
        try {
            Log(level, tag, std::string_view(std::format(fmt, std::forward<Args>(args)...)));
        } catch (...) {
            Log(level, tag, std::string_view("[Log format error]"));
        }
    }

    void Flush();

    // Obtém histórico recente de logs para o visualizador de UI
    std::vector<LogEntry> GetRecentEntries();

    // Callback opcional disparado quando um novo log chega (para UI ativa)
    using LogListener = std::function<void(const LogEntry&)>;
    void SetListener(LogListener listener);
    void ClearListener();

    [[nodiscard]] std::string GetLogFilePath() const;
    // O log da abertura anterior: o ".1", ou o mesmo arquivo se ele não pôde ser trocado ao abrir.
    [[nodiscard]] std::string GetPreviousLogFilePath() const;
    static const char* LevelToString(LogLevel level) noexcept;

private:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
    LogLevel min_level_ = LogLevel::Debug;
};

} // namespace Draw

// Macros ergonômicos e leves (com checagem rápida de nível)
#define LOG_TRACE(tag, ...) \
    do { if (Draw::LogLevel::Trace >= Draw::Logger::Instance().GetLogLevel()) \
         Draw::Logger::Instance().LogFmt(Draw::LogLevel::Trace, tag, __VA_ARGS__); } while(0)

#define LOG_DEBUG(tag, ...) \
    do { if (Draw::LogLevel::Debug >= Draw::Logger::Instance().GetLogLevel()) \
         Draw::Logger::Instance().LogFmt(Draw::LogLevel::Debug, tag, __VA_ARGS__); } while(0)

#define LOG_INFO(tag, ...) \
    do { if (Draw::LogLevel::Info >= Draw::Logger::Instance().GetLogLevel()) \
         Draw::Logger::Instance().LogFmt(Draw::LogLevel::Info, tag, __VA_ARGS__); } while(0)

#define LOG_WARN(tag, ...) \
    do { if (Draw::LogLevel::Warning >= Draw::Logger::Instance().GetLogLevel()) \
         Draw::Logger::Instance().LogFmt(Draw::LogLevel::Warning, tag, __VA_ARGS__); } while(0)

#define LOG_ERROR(tag, ...) \
    do { if (Draw::LogLevel::Error >= Draw::Logger::Instance().GetLogLevel()) \
         Draw::Logger::Instance().LogFmt(Draw::LogLevel::Error, tag, __VA_ARGS__); } while(0)

#define LOG_FATAL(tag, ...) \
    do { if (Draw::LogLevel::Fatal >= Draw::Logger::Instance().GetLogLevel()) \
         Draw::Logger::Instance().LogFmt(Draw::LogLevel::Fatal, tag, __VA_ARGS__); } while(0)
