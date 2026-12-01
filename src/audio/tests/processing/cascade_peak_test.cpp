/**
 * @file
 * @brief Conservative cascade headroom boundary contracts.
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

#include <processing/cascade_peak.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>

namespace {

using wiola::audio::BiquadCoefficients;
using wiola::audio::cascade_peak_db;

TEST(CascadePeak, ConstantGainsAndPureDelaysNeedNoPositiveHeadroom)
{
    const std::array attenuation{BiquadCoefficients{.b0 = 0.5}, BiquadCoefficients{.b0 = 0.5}};
    const std::array delay{
        BiquadCoefficients{.b0 = 0.0, .b1 = 1.0}
    };

    EXPECT_EQ(cascade_peak_db(attenuation), 0.0F);
    EXPECT_EQ(cascade_peak_db(delay), 0.0F);
}

TEST(CascadePeak, RemovableEndpointDoesNotRequireAnUndefinedInverse)
{
    // N(z) = D(z) = 1-z^-1 gives unity, although 1/D has a pole at DC.
    const std::array identity{
        BiquadCoefficients{.b1 = -1.0, .a1 = -1.0}
    };

    EXPECT_EQ(cascade_peak_db(identity), 0.0F);
}

TEST(CascadePeak, NearlyMatchingFactorsRetainTheirRealGainWhenCancellationIsUncertain)
{
    const double delta = std::ldexp(1.0, -50);
    const std::array sections{
        BiquadCoefficients{.b1 = -1.0 + 2.0 * delta, .a1 = -1.0 + delta}
    };
    const auto reserved = cascade_peak_db(sections);

    // At DC N/D = (2*delta)/delta = 2. Matching coefficients within a tolerance
    // must not erase this real 6 dB peak. Check the bound against independent queries.
    EXPECT_NEAR(reserved, 20.0 * std::log10(2.0), 0.00001);

    const wiola::pcm::StreamSpec normalized{.sample_rate = wiola::units::Frequency{2.0}};
    for (int point = 0; point <= 2048; ++point) {
        const auto response =
            sections.front().response_db(normalized, wiola::units::Frequency{point / 2048.0});
        ASSERT_TRUE(response);
        EXPECT_LE(*response, reserved + 0.00001);
    }
}

} // namespace
