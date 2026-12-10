#include "statistics/OnOffPower.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace x17::statistics {
namespace {

class ConditionalBinomial {
public:
    ConditionalBinomial(std::size_t last, double transfer)
        : masses(last + 1), p(transfer / (1.0 + transfer)), q(1.0 / (1.0 + transfer)) { masses[0] = 1; }

    void addTrial(std::size_t n) {
        for (std::size_t k = n; k > 0; --k) masses[k] = q * masses[k] + p * masses[k - 1];
        masses[0] *= q;
    }

    std::vector<double> masses;
private:
    double p, q;
};

std::vector<double> poissonWeights(double mean, std::size_t last) {
    std::vector<double> weights(last + 1);
    weights[0] = std::exp(-mean);
    for (std::size_t i = 1; i <= last; ++i) {
        weights[i] = weights[i - 1] * mean / static_cast<double>(i);
    }
    return weights;
}

} // namespace

std::expected<double, StatisticsError> onOffUpperTail(std::uint64_t on, std::uint64_t off, double transfer) {
    if (!std::isfinite(transfer) || transfer <= 0.0) return std::unexpected(StatisticsError::InvalidOnOffTransfer);
    if (on > MaximumOnOffObservedTotal || off > MaximumOnOffObservedTotal - on) {
        return std::unexpected(StatisticsError::OnOffCountLimit);
    }
    if (on == 0) return 1.0;
    const auto total = static_cast<std::size_t>(on + off);
    ConditionalBinomial binomial(total, transfer);
    for (std::size_t n = 1; n <= total; ++n) binomial.addTrial(n);
    const double tail = std::accumulate(binomial.masses.begin() + static_cast<std::ptrdiff_t>(on),
        binomial.masses.end(), 0.0);
    if (!(tail > 0.0)) return std::unexpected(StatisticsError::NumericalFailure);
    return std::min(tail, 1.0);
}

std::expected<OnOffPower, StatisticsError> onOffPower(
    double controlMean, double signalMean, double transfer, double upperTransfer, double alpha) {
    const double b = controlMean * transfer;
    const double total = controlMean + b + signalMean;
    if (!std::isfinite(controlMean) || controlMean <= 0.0 || !std::isfinite(signalMean) || signalMean < 0.0 ||
        !std::isfinite(transfer) || transfer <= 0.0 || !std::isfinite(upperTransfer) || upperTransfer < transfer ||
        b <= 0.0 || !std::isfinite(total) || total > MaximumOnOffTotalMean) {
        return std::unexpected(StatisticsError::InvalidExpectedCount);
    }
    if (!std::isfinite(alpha) || alpha <= 0.0 || alpha >= 1.0) {
        return std::unexpected(StatisticsError::InvalidSignificanceThreshold);
    }

    // Bound the entire omitted joint probability by the Poisson tail of the larger total.
    const auto last = static_cast<std::size_t>(std::ceil(total + 12 * std::sqrt(total + 1) + 40));
    const auto omitted = PoissonLikelihood::upperTailPValue(last + 1, total);
    if (!omitted || *omitted > 1e-14) return std::unexpected(StatisticsError::NumericalFailure);
    const auto off = poissonWeights(controlMean, last);
    const auto onNull = poissonWeights(b, last);
    const auto onSignal = poissonWeights(b + signalMean, last);
    ConditionalBinomial binomial(last, upperTransfer);
    OnOffPower result;
    for (std::size_t n = 1; n <= last; ++n) {
        binomial.addTrial(n);
        double upperTail = 0;
        for (std::size_t on = n; on > 0; --on) {
            upperTail += binomial.masses[on];
            if (upperTail > alpha) break;
            result.falsePositiveRate += off[n - on] * onNull[on];
            result.power += off[n - on] * onSignal[on];
        }
    }
    result.power = std::min(result.power, 1.0);
    result.falsePositiveRate = std::min(result.falsePositiveRate, 1.0);
    return result;
}

} // namespace x17::statistics
