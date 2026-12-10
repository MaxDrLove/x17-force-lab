#include "controllers/ApplicationController.h"
#include "core/Logger.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace x17;
using core::LogLevel;

namespace {

[[nodiscard]] std::vector<std::string> messages(const std::vector<core::LogEntry>& entries) {
    std::vector<std::string> out;
    for (const auto& entry : entries) {
        out.push_back(entry.message);
    }
    return out;
}

[[nodiscard]] bool contains(const std::vector<core::LogEntry>& entries, LogLevel level, std::string_view category,
                            std::string_view prefix) {
    return std::ranges::any_of(entries, [&](const core::LogEntry& entry) {
        return entry.level == level && entry.category == category && entry.message.starts_with(prefix);
    });
}

template <typename Predicate>
bool waitUntil(Predicate predicate) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{120};
    while (!predicate()) {
        if (std::chrono::steady_clock::now() > deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return true;
}

} // namespace

TEST_CASE("Logger keeps the most recent entries in a ring buffer", "[core][logging]") {
    core::Logger logger{3};
    for (int i = 1; i <= 5; ++i) {
        logger.info("test", std::to_string(i));
    }
    REQUIRE(logger.size() == 3);
    CHECK(logger.lastSequence() == 5);
    CHECK(logger.discardedCount() == 2);
    const auto retained = logger.entries();
    CHECK(messages(retained) == std::vector<std::string>{"3", "4", "5"});
    CHECK(retained.front().sequence == 3);
    CHECK(retained.back().sequence == 5);

    logger.clear();
    CHECK(logger.size() == 0);
    CHECK(logger.discardedCount() == 0);
    CHECK(logger.lastSequence() == 5);
    logger.warning("test", "after clear");
    REQUIRE(logger.entries().size() == 1);
    CHECK(logger.entries().front().sequence == 6);
}

TEST_CASE("Logger applies the recording level and the query level", "[core][logging]") {
    core::Logger logger{10, LogLevel::Info};
    logger.trace("test", "trace");
    logger.debug("test", "debug");
    CHECK(logger.lastSequence() == 0);
    logger.info("test", "info");
    logger.warning("test", "warning");
    logger.error("test", "error");
    logger.critical("test", "critical");
    CHECK(messages(logger.entries(LogLevel::Warning)) == std::vector<std::string>{"warning", "error", "critical"});
    CHECK(messages(logger.entries(LogLevel::Critical)) == std::vector<std::string>{"critical"});

    logger.setMinimumLevel(LogLevel::Trace);
    logger.trace("test", "trace");
    CHECK(logger.entries().back().level == LogLevel::Trace);

    CHECK(core::parseLogLevel("warn") == LogLevel::Warning);
    CHECK(core::parseLogLevel("Critical") == LogLevel::Critical);
    CHECK(core::parseLogLevel("TRACE") == LogLevel::Trace);
    CHECK_FALSE(core::parseLogLevel("verbose").has_value());
}

TEST_CASE("Log entries are formatted with UTC millisecond timestamps", "[core][logging]") {
    using namespace std::chrono;
    core::LogEntry entry{.sequence = 1,
                         .time = sys_days{year{2025} / January / 2} + hours{3} + minutes{4} + seconds{5} +
                                 milliseconds{67} + microseconds{890},
                         .level = LogLevel::Error,
                         .category = "simulation",
                         .message = "Run failed"};
    CHECK(core::formatLogEntry(entry) == "2025-01-02 03:04:05.067Z [ERROR] simulation: Run failed");
    entry.category.clear();
    entry.level = LogLevel::Info;
    CHECK(core::formatLogEntry(entry) == "2025-01-02 03:04:05.067Z [INFO] Run failed");
}

TEST_CASE("Logger accepts concurrent writers and notifies the sink in sequence order", "[core][logging]") {
    core::Logger logger{1000};
    std::uint64_t sinkCalls = 0;
    bool ordered = true;
    logger.setSink([&](const core::LogEntry& entry) {
        ordered = ordered && entry.sequence == sinkCalls + 1;
        ++sinkCalls;
    });
    {
        std::vector<std::jthread> writers;
        for (int t = 0; t < 8; ++t) {
            writers.emplace_back([&logger, t] {
                for (int i = 0; i < 500; ++i) {
                    logger.debug("thread", std::to_string(t));
                }
            });
        }
    }
    CHECK(logger.lastSequence() == 4000);
    CHECK(sinkCalls == 4000);
    CHECK(ordered);
    CHECK(logger.size() == 1000);
    CHECK(logger.discardedCount() == 3000);
    const auto retained = logger.entries();
    for (std::size_t i = 1; i < retained.size(); ++i) {
        CHECK(retained[i].sequence == retained[i - 1].sequence + 1);
    }
    CHECK(retained.back().sequence == 4000);
}

TEST_CASE("Controllers record parameters, runs and validation results in the application log",
          "[core][logging][controllers]") {
    controllers::ApplicationController app;
    auto& logger = app.logger();

    controllers::X17ParameterInput input;
    input.massMeV = -1.0;
    CHECK_FALSE(app.x17Parameters().apply(input).applied);
    CHECK(contains(logger.entries(), LogLevel::Warning, "parameters",
                   "Parameters rejected: mass: Mass must be strictly positive."));

    input.massMeV = 17.0;
    input.electronCoupling = 4.0;
    REQUIRE(app.x17Parameters().apply(input).applied);
    CHECK(contains(logger.entries(), LogLevel::Info, "parameters",
                   "Hypothetical parameters applied: Vector (1\u207B), m_X = 17 MeV/c^2, width not set, g_e 4,"));
    CHECK(contains(logger.entries(), LogLevel::Warning, "parameters", "electronCoupling: g\u00B2/4\u03C0 = 1.27 > 1"));

    CHECK_FALSE(app.simulation().start(0, 3, 2));
    CHECK(contains(logger.entries(), LogLevel::Warning, "simulation",
                   "Run not started: Event count must be greater than zero."));

    REQUIRE(app.simulation().start(200, 3, 2));
    CHECK(contains(logger.entries(), LogLevel::Info, "simulation",
                   "Run started: 200 events, seed 3, 2 worker threads; m_X = 17 MeV/c^2, Vector (1\u207B); "
                   "isotropic phase-space approximation; parent T = 0 MeV, along +z; truth level (no detector)"));
    // The outcome is logged just after the snapshot is published, so wait for the entry itself.
    REQUIRE(waitUntil([&] {
        return contains(logger.entries(), LogLevel::Info, "simulation", "Run completed: 200 events in ");
    }));
    CHECK(app.simulation().snapshot().status == controllers::SimulationRunStatus::Completed);

    REQUIRE(app.validation().startValidationSuite(2));
    REQUIRE(waitUntil([&] { return app.validation().validationSnapshot().status != services::JobStatus::Running; }));
    REQUIRE(app.validation().validationSnapshot().status == services::JobStatus::Completed);
    const auto entries = logger.entries(LogLevel::Info);
    CHECK(contains(entries, LogLevel::Info, "validation",
                   "Validation suite started: m_X = 17 MeV/c^2, Vector, seed 17, 2 worker threads"));
    const auto passLines = std::ranges::count_if(entries, [](const core::LogEntry& entry) {
        return entry.category == "validation" && entry.message.starts_with("PASS ");
    });
    CHECK(passLines == 5);
    CHECK(contains(entries, LogLevel::Info, "validation", "PASS EnergyMomentumConservation: "));
    CHECK(entries.back().message == "Validation suite completed: 5 PASS, 0 WARNING, 0 FAIL");
}
