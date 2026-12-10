#pragma once

#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stop_token>
#include <system_error>
#include <thread>
#include <utility>

namespace x17::services {

enum class JobStatus { Idle, Running, Completed, Cancelled, Failed };
enum class JobError { AlreadyRunning, WorkerUnavailable, OutOfMemory };

[[nodiscard]] constexpr const char* describe(JobError error) noexcept {
    switch (error) {
    case JobError::AlreadyRunning: return "A calculation is already running.";
    case JobError::WorkerUnavailable: return "A calculation worker could not be started.";
    case JobError::OutOfMemory: return "There is not enough memory for this calculation.";
    }
    return "Unknown worker error.";
}

template <typename Result, typename Error>
struct JobSnapshot {
    JobStatus status{JobStatus::Idle};
    std::size_t completed{};
    std::size_t requested{};
    bool cancellationRequested{};
    std::optional<Error> error;
    std::optional<JobError> workerError;
    std::shared_ptr<const Result> result;
};

template <typename Result, typename Error>
class BackgroundJob {
public:
    BackgroundJob() = default;
    BackgroundJob(const BackgroundJob&) = delete;
    BackgroundJob& operator=(const BackgroundJob&) = delete;
    ~BackgroundJob() {
        cancel();
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    template <typename Work>
    [[nodiscard]] std::expected<void, JobError> start(Work work) {
        std::lock_guard workerLock{workerMutex_};
        {
            std::lock_guard lock{snapshotMutex_};
            if (snapshot_.status == JobStatus::Running) {
                return std::unexpected(JobError::AlreadyRunning);
            }
        }
        if (worker_.joinable()) {
            worker_.join();
        }
        {
            std::lock_guard lock{snapshotMutex_};
            snapshot_ = {.status = JobStatus::Running};
        }
        try {
            worker_ = std::jthread([this, work = std::move(work)](std::stop_token stop) {
                const auto progress = [this](std::size_t completed, std::size_t requested) {
                    std::lock_guard lock{snapshotMutex_};
                    snapshot_.completed = completed;
                    snapshot_.requested = requested;
                };
                try {
                    auto result = work(stop, progress);
                    if (result) {
                        auto stored = std::make_shared<const Result>(std::move(*result));
                        std::lock_guard lock{snapshotMutex_};
                        snapshot_.result = std::move(stored);
                        snapshot_.status = JobStatus::Completed;
                    } else {
                        std::lock_guard lock{snapshotMutex_};
                        snapshot_.error = result.error();
                        snapshot_.status = stop.stop_requested() ? JobStatus::Cancelled : JobStatus::Failed;
                    }
                } catch (const std::bad_alloc&) {
                    fail(JobError::OutOfMemory);
                } catch (const std::system_error&) {
                    fail(JobError::WorkerUnavailable);
                }
            });
        } catch (const std::system_error&) {
            fail(JobError::WorkerUnavailable);
            return std::unexpected(JobError::WorkerUnavailable);
        } catch (const std::bad_alloc&) {
            fail(JobError::OutOfMemory);
            return std::unexpected(JobError::OutOfMemory);
        }
        return {};
    }

    void cancel() {
        std::lock_guard workerLock{workerMutex_};
        std::lock_guard lock{snapshotMutex_};
        if (snapshot_.status == JobStatus::Running && worker_.joinable()) {
            snapshot_.cancellationRequested = true;
            worker_.request_stop();
        }
    }

    [[nodiscard]] JobSnapshot<Result, Error> snapshot() const {
        std::lock_guard lock{snapshotMutex_};
        return snapshot_;
    }

private:
    void fail(JobError error) {
        std::lock_guard lock{snapshotMutex_};
        snapshot_.status = JobStatus::Failed;
        snapshot_.workerError = error;
    }

    mutable std::mutex snapshotMutex_;
    std::mutex workerMutex_;
    JobSnapshot<Result, Error> snapshot_;
    std::jthread worker_;
};

} // namespace x17::services
