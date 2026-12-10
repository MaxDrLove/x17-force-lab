#include "core/Logger.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <new>
#include <utility>

namespace x17::core {

std::optional<LogLevel> parseLogLevel(std::string_view text) noexcept {
    const auto equals = [text](std::string_view name) {
        return std::ranges::equal(text, name, [](char a, char b) {
            return std::toupper(static_cast<unsigned char>(a)) == std::toupper(static_cast<unsigned char>(b));
        });
    };
    for (const auto level : kLogLevels) {
        if (equals(toString(level))) {
            return level;
        }
    }
    if (equals("WARN")) {
        return LogLevel::Warning;
    }
    return std::nullopt;
}

std::string formatLogTimestamp(std::chrono::system_clock::time_point time) {
    return std::format("{:%Y-%m-%d %H:%M:%S}Z", std::chrono::floor<std::chrono::milliseconds>(time));
}

std::string formatLogEntry(const LogEntry& entry) {
    if (entry.category.empty()) {
        return std::format("{} [{}] {}", formatLogTimestamp(entry.time), toString(entry.level), entry.message);
    }
    return std::format("{} [{}] {}: {}", formatLogTimestamp(entry.time), toString(entry.level), entry.category,
                       entry.message);
}

Logger::Logger(std::size_t capacity, LogLevel minimumLevel)
    : capacity_(std::max<std::size_t>(capacity, 1)), minimumLevel_(minimumLevel) {}

void Logger::log(LogLevel level, std::string_view category, std::string_view message) noexcept {
    if (!isEnabled(level)) {
        return;
    }
    const auto now = std::chrono::system_clock::now();
    try {
        std::lock_guard lock{mutex_};
        try {
            LogEntry entry{.sequence = sequence_ + 1, .time = now, .level = level,
                           .category = std::string{category}, .message = std::string{message}};
            std::size_t index = next_;
            if (buffer_.size() < capacity_) {
                index = buffer_.size();
                buffer_.push_back(std::move(entry));
            } else {
                buffer_[index] = std::move(entry);
                ++discarded_;
            }
            next_ = (index + 1) % capacity_;
            ++sequence_;
            if (sink_) {
                try {
                    sink_(buffer_[index]);
                } catch (...) {
                    // A failing observer must not lose the recorded entry or propagate.
                }
            }
        } catch (const std::bad_alloc&) {
            ++dropped_;
        }
    } catch (...) {
        // Mutex failure: the entry is lost; logging never throws.
    }
}

void Logger::setMinimumLevel(LogLevel level) noexcept {
    minimumLevel_.store(level, std::memory_order_relaxed);
}

LogLevel Logger::minimumLevel() const noexcept {
    return minimumLevel_.load(std::memory_order_relaxed);
}

bool Logger::isEnabled(LogLevel level) const noexcept {
    return level >= minimumLevel();
}

void Logger::setSink(Sink sink) {
    std::lock_guard lock{mutex_};
    sink_ = std::move(sink);
}

std::vector<LogEntry> Logger::entries(LogLevel minimumLevel) const {
    std::lock_guard lock{mutex_};
    std::vector<LogEntry> out;
    out.reserve(buffer_.size());
    const std::size_t start = buffer_.size() < capacity_ ? 0 : next_;
    for (std::size_t i = 0; i < buffer_.size(); ++i) {
        const auto& entry = buffer_[(start + i) % buffer_.size()];
        if (entry.level >= minimumLevel) {
            out.push_back(entry);
        }
    }
    return out;
}

std::uint64_t Logger::lastSequence() const noexcept {
    std::lock_guard lock{mutex_};
    return sequence_;
}

std::size_t Logger::size() const noexcept {
    std::lock_guard lock{mutex_};
    return buffer_.size();
}

std::uint64_t Logger::discardedCount() const noexcept {
    std::lock_guard lock{mutex_};
    return discarded_;
}

std::uint64_t Logger::droppedCount() const noexcept {
    std::lock_guard lock{mutex_};
    return dropped_;
}

void Logger::clear() noexcept {
    std::lock_guard lock{mutex_};
    buffer_.clear();
    next_ = 0;
    discarded_ = 0;
    dropped_ = 0;
}

} // namespace x17::core
