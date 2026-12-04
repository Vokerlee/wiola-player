/**
 * @file
 * @brief Complementary low/high frequency splitting.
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

#pragma once

#include <cmath>
#include <numbers>

namespace wiola::audio {

/// Complementary first-order split: high = input - low, so unity recombines exactly.
/// Interpolating the stable low-pass pole preserves DC gain during frequency changes.
class ComplementaryCrossover {
public:
    void configure(double rate, double frequency) noexcept
    {
        smoothing_ = -std::expm1(-1 / (0.02 * rate));
        set_frequency(rate, frequency);
        pole_ = target_;
        reset();
    }

    void set_frequency(double rate, double frequency) noexcept
    {
        const double k = std::tan(std::numbers::pi * frequency / rate);
        target_ = (1 - k) / (1 + k);
    }

    double low(double input) noexcept
    {
        pole_ += smoothing_ * (target_ - pole_);
        const double result = (1 - pole_) * 0.5 * (input + previous_) + pole_ * low_;
        previous_ = input;
        low_ = result;
        return result;
    }

    void reset() noexcept { previous_ = low_ = 0; }

private:
    double pole_{0}, target_{0}, smoothing_{1};
    double previous_{0}, low_{0};
};

} // namespace wiola::audio
