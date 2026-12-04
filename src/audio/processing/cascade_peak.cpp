/**
 * @file
 * @brief Conservative cancellation-aware headroom for prepared cascades.
 * @author Roman Glaz
 * @copyright (c) 2026, <vokerlee@gmail.com>
 *
 * Wiola is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Wiola is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Wiola. If not, see <http://www.gnu.org/licenses/>.
 */

#include "cascade_peak.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>

namespace wiola::audio {

namespace {

// N(z)/g = D(z) + E(z). Removing a nearly common factor costs at most
// 20 log10(1 + ||E||_1 max |1/D|), retained as an explicit outward error budget.
double cancel_factors(std::span<BiquadCoefficients> sections) noexcept
{
    double correction{0.0};

    for (auto& numerator : sections) {
        if (numerator.b0 == 0.0 || (numerator.b1 == 0.0 && numerator.b2 == 0.0))
            continue;

        for (auto& denominator : sections) {
            if (denominator.a1 == 0.0 && denominator.a2 == 0.0)
                continue;

            const long double gain = numerator.b0;
            const long double first = gain * denominator.a1;
            const long double second = gain * denominator.a2;
            const long double scale = std::abs(numerator.b1) + std::abs(numerator.b2) +
                std::abs(first) + std::abs(second);
            const long double residual =
                std::abs(numerator.b1 - first) + std::abs(numerator.b2 - second);

            // Matching tolerance selects candidates; the error budget, not this tolerance,
            // establishes the response bound. Uncertain matches retain their original factors.
            if (residual > 32.0L * std::numeric_limits<double>::epsilon() * scale)
                continue;

            const BiquadCoefficients inverse{.a1 = denominator.a1, .a2 = denominator.a2};
            const auto peak = inverse.peak_db();
            if (!peak || !std::isfinite(*peak))
                continue;

            const long double error =
                (residual + 8.0L * std::numeric_limits<long double>::epsilon() * scale) /
                std::abs(gain);
            const double bound = 20.0 / std::log(10.0) *
                std::log1p(static_cast<double>(error) * std::pow(10.0, *peak / 20.0));
            if (!std::isfinite(bound) || bound > 0.05 / sections.size())
                continue;

            correction += std::nextafter(bound, std::numeric_limits<double>::infinity());
            numerator.b1 = numerator.b2 = 0.0;
            denominator.a1 = denominator.a2 = 0.0;
            break;
        }
    }

    return correction;
}

} // namespace

// Each interval sums section maxima over the same frequency range. Splitting the
// largest bound converges to the cascade peak instead of adding unrelated band peaks.
float cascade_peak_db(std::span<const BiquadCoefficients> coefficients) noexcept
{
    std::array<BiquadCoefficients, EqualizerProgram::capacity + ToneSettings::count> reduced;
    auto sections = std::span{reduced}.first(coefficients.size());
    std::ranges::copy(coefficients, sections.begin());
    const double correction = cancel_factors(sections);

    struct Interval {
        double first;
        double last;
        double bound;
    };

    constexpr pcm::StreamSpec normalized{.sample_rate = units::Frequency{2.0}, .num_channels = 1};
    constexpr double tolerance_db{0.05};
    // Fixed workspace bounds control-thread work and preserves allocation-free publication.
    std::array<Interval, 128> pending;
    std::size_t count{0};
    double observed{0.0};
    const auto inspect = [&](double first, double last) {
        const units::Frequency middle{std::midpoint(first, last)};
        double bound{0.0};
        double measured{0.0};
        for (const auto& section : sections) {
            bound += section.peak_db(normalized, units::Frequency{first}, units::Frequency{last})
                         .value_or(0.0);
            measured += section.response_db(normalized, middle).value_or(0.0);
        }
        observed = std::max(observed, measured);
        return Interval{first, last, bound};
    };
    const auto less = [](const Interval& lhs, const Interval& rhs) {
        return lhs.bound < rhs.bound;
    };
    const auto push = [&](Interval interval) {
        pending[count++] = interval;
        std::push_heap(pending.begin(), pending.begin() + count, less);
    };
    push(inspect(0.0, 1.0));
    while (count < pending.size() && pending.front().bound > observed + tolerance_db) {
        std::pop_heap(pending.begin(), pending.begin() + count, less);
        const auto interval = pending[--count];
        const auto middle = std::midpoint(interval.first, interval.last);
        push(inspect(interval.first, middle));
        push(inspect(middle, interval.last));
    }
    // Even at the work limit this remains an upper bound, not an undersampled estimate.
    const double peak = std::max(observed, pending.front().bound) + correction;
    if (peak <= 1e-7)
        return 0.0F;
    const auto rounded = static_cast<float>(peak);
    return rounded < peak ? std::nextafter(rounded, std::numeric_limits<float>::infinity())
                          : rounded;
}

} // namespace wiola::audio
