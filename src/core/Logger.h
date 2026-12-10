#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x17::core {

enum class LogLevel : std::uint8_t { Trace, Debug, Info, Warning, Error, Critical };

inline constexpr std::array kLogLevels{LogLevel::Trace, LogLevel::Debug, LogLevel::Info,
                                       LogLevel::Warning, LogLevel::Error, LogLevel::Critical};

[[nodiscard]] constexpr std::string_view toString(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Trace: return "TRACE";
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warning: return "WARNING";
    case LogLevel::Error: return "ERROR";
    case LogLevel::Critical: return "CRITICAL";
    }
    return "UNKNOWN";
}

/// Case-insensitive; accepts the names returned by toString and "Warn".
[[nodiscard]] std::optional<LogLevel> parseLogLevel(std::string_view text) noexcept;

struct LogEntry {
    std::uint64_t sequence{};
    std::chrono::system_clock::time_point time{};
    LogLevel level{LogLevel::Info};
    std::string category;
    std::string message;
};

/// "YYYY-MM-DD hh:mm:ss.mmmZ" (UTC, millisecond resolution).
[[nodiscard]] std::string formatLogTimestamp(std::chrono::system_clock::time_point time);
/// "YYYY-MM-DD hh:mm:ss.mmmZ [LEVEL] category: message".
[[nodiscard]] std::string formatLogEntry(const LogEntry& entry);

/// Thread-safe in-memory log. Keeps the most recent `capacity` entries in a ring buffer;
/// older entries are overwritten and counted as discarded. Entries below the minimum level
/// are ignored. Logging never throws: an entry that cannot be allocated is counted as dropped.
class Logger {
public:
    static constexpr std::size_t DefaultCapacity = 2000;
    using Sink = std::function<void(const LogEntry&)>;

    explicit Logger(std::size_t capacity = DefaultCapacity, LogLevel minimumLevel = LogLevel::Trace);
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void log(LogLevel level, std::string_view category, std::string_view message) noexcept;
    void trace(std::string_view category, std::string_view message) noexcept { log(LogLevel::Trace, category, message); }
    void debug(std::string_view category, std::string_view message) noexcept { log(LogLevel::Debug, category, message); }
    void info(std::string_view category, std::string_view message) noexcept { log(LogLevel::Info, category, message); }
    void warning(std::string_view category, std::string_view message) noexcept { log(LogLevel::Warning, category, message); }
    void error(std::string_view category, std::string_view message) noexcept { log(LogLevel::Error, category, message); }
    void critical(std::string_view category, std::string_view message) noexcept { log(LogLevel::Critical, category, message); }

    void setMinimumLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel minimumLevel() const noexcept;
    [[nodiscard]] bool isEnabled(LogLevel level) const noexcept;

    /// Optional observer called for each recorded entry while the logger lock is held,
    /// so entries arrive in sequence order. The sink must not call back into the logger.
    void setSink(Sink sink);

    /// Retained entries at or above `minimumLevel`, oldest first.
    [[nodiscard]] std::vector<LogEntry> entries(LogLevel minimumLevel = LogLevel::Trace) const;
    /// Sequence number of the most recent entry; 0 before the first entry. Monotonic, also across clear().
    [[nodiscard]] std::uint64_t lastSequence() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] std::size_t size() const noexcept;
    /// Entries overwritten by newer ones since the last clear().
    [[nodiscard]] std::uint64_t discardedCount() const noexcept;
    /// Entries that could not be recorded because memory was exhausted.
    [[nodiscard]] std::uint64_t droppedCount() const noexcept;
    void clear() noexcept;

private:
    const std::size_t capacity_;
    mutable std::mutex mutex_;
    std::vector<LogEntry> buffer_;
    std::size_t next_{};
    std::uint64_t sequence_{};
    std::uint64_t discarded_{};
    std::uint64_t dropped_{};
    std::atomic<LogLevel> minimumLevel_;
    Sink sink_;
};

} // namespace x17::core
