#include "logger.hpp"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <iostream>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Draw {

const char* Logger::LevelToString(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Trace:   return "TRACE";
        case LogLevel::Debug:   return "DEBUG";
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error:   return "ERROR";
        case LogLevel::Fatal:   return "FATAL";
        default:                return "UNKNOWN";
    }
}

namespace {
    const char* LevelAnsiColor(LogLevel level) noexcept {
        switch (level) {
            case LogLevel::Trace:   return "\033[90m";       // Cinza
            case LogLevel::Debug:   return "\033[36m";       // Ciano
            case LogLevel::Info:    return "\033[32m";       // Verde
            case LogLevel::Warning: return "\033[33m";       // Amarelo
            case LogLevel::Error:   return "\033[1;31m";     // Vermelho Brilhante
            case LogLevel::Fatal:   return "\033[1;37;41m";  // Branco em fundo vermelho
            default:                return "\033[0m";
        }
    }
    const char* AnsiReset = "\033[0m";

    std::string FormatTimestamp(const std::chrono::system_clock::time_point& tp) {
        auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch()) % 1000;
        std::time_t tt = std::chrono::system_clock::to_time_t(tp);
        std::tm tm_buf{};
#if defined(_WIN32)
        localtime_s(&tm_buf, &tt);
#else
        localtime_r(&tt, &tm_buf);
#endif
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d.%03d",
                      tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday,
                      tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec,
                      static_cast<int>(millis.count()));
        return std::string(buf);
    }

    std::string ResolveDefaultLogFilePath() {
#if defined(_WIN32)
        const char* local_app = std::getenv("LOCALAPPDATA");
        std::filesystem::path base = (local_app && *local_app)
            ? std::filesystem::path(local_app)
            : std::filesystem::temp_directory_path();
#else
        const char* xdg = std::getenv("XDG_DATA_HOME");
        std::filesystem::path base;
        if (xdg && *xdg) {
            base = std::filesystem::path(xdg);
        } else {
            const char* home = std::getenv("HOME");
            base = (home && *home)
                ? (std::filesystem::path(home) / ".local" / "share")
                : std::filesystem::temp_directory_path();
        }
#endif
        std::filesystem::path log_dir = base / "DRAW" / "logs";
        std::error_code ec;
        std::filesystem::create_directories(log_dir, ec);
        return (log_dir / "draw.log").string();
    }
}

struct Logger::Impl {
    std::string log_file_path;
    std::ofstream file_stream;

    std::mutex queue_mutex;
    // De quem está gravando (a thread do log ou um Flush): arquivo, contagem e troca. Sempre pedida
    // com queue_mutex presa, na retirada do lote: os lotes chegam ao arquivo na ordem em que saíram.
    std::mutex write_mutex;
    std::condition_variable cv;
    std::vector<LogEntry> incoming_queue;
    std::atomic<bool> is_running{false};
    std::thread worker_thread;

    // Buffer circular para consulta rápida no visualizador da UI
    static constexpr size_t MAX_RECENT_LOGS = 2000;
    std::mutex recent_mutex;
    std::deque<LogEntry> recent_logs;

    std::mutex listener_mutex;
    LogListener active_listener = nullptr;

    // Política de retenção e rotação cíclica
    static constexpr size_t MAX_LOG_SIZE_BYTES = 5 * 1024 * 1024; // 5 MB por arquivo
    static constexpr int MAX_BACKUP_FILES = 3;                     // Guarda até 3 backups (.1, .2, .3)
    size_t current_file_bytes = 0;
    std::string previous_log_path;

    // Cada abertura do programa tem o seu arquivo: o anterior vira .1, o .1 vira .2 e o .2 vira .3.
    // Devolve se o arquivo trocou.
    bool RotateLogFiles() {
        std::error_code ec;
        if (file_stream.is_open()) {
            file_stream.flush();
            file_stream.close();
        }
        // O atual sai do lugar primeiro. Se não der (no Windows, outra janela do DRAW está com ele
        // aberto), nada se perde: os antigos ficam onde estão e este continua no mesmo arquivo.
        const std::string leaving = log_file_path + ".rotating";
        std::filesystem::rename(log_file_path, leaving, ec);
        const bool rotated = !ec;
        if (rotated) {
            // Elimina o que passa do limite (draw.log.3 em diante e o .old de versões antigas).
            for (int i = MAX_BACKUP_FILES; i <= MAX_BACKUP_FILES + 10; ++i) {
                std::filesystem::remove(log_file_path + "." + std::to_string(i), ec);
            }
            std::filesystem::remove(log_file_path + ".old", ec);
            for (int i = MAX_BACKUP_FILES - 1; i >= 1; --i) {
                std::filesystem::rename(log_file_path + "." + std::to_string(i),
                                        log_file_path + "." + std::to_string(i + 1), ec);
            }
            std::filesystem::rename(leaving, log_file_path + ".1", ec);
        }
        // Acrescentando: o registro de queda escreve no mesmo arquivo por fora desta classe.
        file_stream.open(log_file_path, std::ios::out | std::ios::app);
        current_file_bytes = 0;
        return rotated;
    }

    void WorkerLoop() {
        std::vector<LogEntry> processing_batch;
        processing_batch.reserve(256);

        while (is_running.load(std::memory_order_relaxed)) {
            std::unique_lock<std::mutex> writing;
            {
                std::unique_lock<std::mutex> lock(queue_mutex);
                cv.wait_for(lock, std::chrono::milliseconds(200), [this] {
                    return !incoming_queue.empty() || !is_running.load(std::memory_order_relaxed);
                });

                if (incoming_queue.empty() && !is_running.load(std::memory_order_relaxed)) {
                    break;
                }

                writing = std::unique_lock<std::mutex>(write_mutex);
                processing_batch.swap(incoming_queue);
            }

            if (!processing_batch.empty()) {
                WriteBatch(processing_batch);
                processing_batch.clear();
            }
        }

        // Drena itens remanescentes durante shutdown
        std::unique_lock<std::mutex> writing;
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            writing = std::unique_lock<std::mutex>(write_mutex);
            if (!incoming_queue.empty()) {
                processing_batch.swap(incoming_queue);
            }
        }
        if (!processing_batch.empty()) {
            WriteBatch(processing_batch);
        }
    }

    void WriteBatch(const std::vector<LogEntry>& batch) {
        for (const auto& entry : batch) {
            std::string time_str = FormatTimestamp(entry.timestamp);
            const char* lvl_str = LevelToString(entry.level);

            // 1. Saída de Console Colorida
            std::ostream& out = (entry.level >= LogLevel::Error) ? std::cerr : std::cout;
            out << LevelAnsiColor(entry.level)
                << "[" << time_str << "] [" << lvl_str << "] [" << entry.tag << "] "
                << AnsiReset << entry.message << "\n";

            // 2. Gravação em Arquivo
            if (file_stream.is_open()) {
                std::string line = "[" + time_str + "] [" + lvl_str + "] [" + entry.tag + "] " + entry.message + "\n";
                file_stream << line;
                current_file_bytes += line.size();
            }
        }

        if (file_stream.is_open()) {
            file_stream.flush();

            if (current_file_bytes >= MAX_LOG_SIZE_BYTES) {
                RotateLogFiles();
            }
        }
    }
};

Logger::Logger() : impl_(std::make_unique<Impl>()) {}

Logger::~Logger() {
    Shutdown();
}

Logger& Logger::Instance() {
    static Logger s_instance;
    return s_instance;
}

void Logger::Initialize(const std::string& custom_file_path) {
    if (impl_->is_running.load(std::memory_order_relaxed)) {
        return;
    }

    std::string path = custom_file_path;
    if (path.empty()) {
        path = ResolveDefaultLogFilePath();
    }

    impl_->log_file_path = path;

    impl_->previous_log_path = impl_->RotateLogFiles() ? path + ".1" : path;
    impl_->is_running.store(true, std::memory_order_relaxed);
    impl_->worker_thread = std::thread(&Logger::Impl::WorkerLoop, impl_.get());
}

void Logger::Shutdown() {
    if (!impl_->is_running.load(std::memory_order_relaxed)) {
        return;
    }

    impl_->is_running.store(false, std::memory_order_relaxed);
    impl_->cv.notify_all();

    if (impl_->worker_thread.joinable()) {
        impl_->worker_thread.join();
    }

    if (impl_->file_stream.is_open()) {
        impl_->file_stream.flush();
        impl_->file_stream.close();
    }
}

void Logger::Log(LogLevel level, std::string_view tag, std::string_view message) {
    if (level < min_level_) {
        return;
    }

    LogEntry entry;
    entry.timestamp = std::chrono::system_clock::now();
    entry.level = level;
    entry.tag = std::string(tag);
    entry.message = std::string(message);

    // 1. Armazena no buffer recente para visualizador de UI
    {
        std::lock_guard<std::mutex> lock(impl_->recent_mutex);
        if (impl_->recent_logs.size() >= Impl::MAX_RECENT_LOGS) {
            impl_->recent_logs.pop_front();
        }
        impl_->recent_logs.push_back(entry);
    }

    // 2. Notifica listener ativo se houver (janela de log aberta)
    {
        std::lock_guard<std::mutex> lock(impl_->listener_mutex);
        if (impl_->active_listener) {
            impl_->active_listener(entry);
        }
    }

    // 3. Enfileira para a thread assíncrona de escrita em disco
    {
        std::lock_guard<std::mutex> lock(impl_->queue_mutex);
        impl_->incoming_queue.push_back(std::move(entry));
    }
    impl_->cv.notify_one();
}

void Logger::Flush() {
    std::vector<LogEntry> batch;
    std::unique_lock<std::mutex> writing;
    {
        std::lock_guard<std::mutex> lock(impl_->queue_mutex);
        writing = std::unique_lock<std::mutex>(impl_->write_mutex);
        batch.swap(impl_->incoming_queue);
    }
    if (!batch.empty()) {
        impl_->WriteBatch(batch);
    }
    if (impl_->file_stream.is_open()) {
        impl_->file_stream.flush();
    }
}

std::vector<LogEntry> Logger::GetRecentEntries() {
    std::lock_guard<std::mutex> lock(impl_->recent_mutex);
    return std::vector<LogEntry>(impl_->recent_logs.begin(), impl_->recent_logs.end());
}

void Logger::SetListener(LogListener listener) {
    std::lock_guard<std::mutex> lock(impl_->listener_mutex);
    impl_->active_listener = std::move(listener);
}

void Logger::ClearListener() {
    std::lock_guard<std::mutex> lock(impl_->listener_mutex);
    impl_->active_listener = nullptr;
}

std::string Logger::GetLogFilePath() const {
    return impl_->log_file_path;
}

std::string Logger::GetPreviousLogFilePath() const {
    return impl_->previous_log_path;
}

} // namespace Draw
