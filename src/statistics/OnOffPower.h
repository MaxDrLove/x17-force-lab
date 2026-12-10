#pragma once

#include "statistics/StatisticalEngine.h"

namespace x17::statistics {

struct OnOffPower {
    double falsePositiveRate{};
    double power{};
};

inline constexpr double MaximumOnOffTotalMean = 256.0;
inline constexpr std::uint64_t MaximumOnOffObservedTotal = 1024;

/// One-sided conditional tail at a specified (or upper-bound) signal/control transfer.
[[nodiscard]] std::expected<double, StatisticsError> onOffUpperTail(
    std::uint64_t on, std::uint64_t off, double transfer);

/// Independent Poisson regions, no signal in control. Test the excess conditional on their total.
/// The test covers any transfer <= upperTransfer; rates are evaluated at the nominal transfer.
[[nodiscard]] std::expected<OnOffPower, StatisticsError> onOffPower(
    double controlMean, double signalMean, double transfer, double upperTransfer, double alpha);

} // namespace x17::statistics
