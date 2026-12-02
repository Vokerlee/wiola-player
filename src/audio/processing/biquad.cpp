/**
 * @file
 * @brief One second-order section.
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

#include "biquad.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace wiola::audio {

std::optional<double> BiquadCoefficients::response_db(pcm::StreamSpec spec,
    units::Frequency frequency) const noexcept
{
    const double rate{spec.sample_rate.hz()};
    const double tone{frequency.hz()};

    if (!std::isfinite(rate) || rate <= 0.0 || !std::isfinite(tone) || tone < 0.0 ||
        tone > rate / 2.0)
        return std::nullopt;

    for (const double coefficient : {b0, b1, b2, a1, a2}) {
        if (!std::isfinite(coefficient))
            return std::nullopt;
    }

    // H(z) = (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2).
    // Use the renderer's coefficients, rather than an idealized analog response.
    auto delay = std::polar(1.0, -2.0 * std::numbers::pi * (tone / rate));

    // Nyquist is exactly z^-1 = -1; sin(pi)'s rounding residue must not hide a pole or zero.
    if (tone == rate / 2.0)
        delay = {-1.0, 0.0};

    const auto twice = delay * delay;
    const double numerator = std::abs(static_cast<double>(b0) + static_cast<double>(b1) * delay +
        static_cast<double>(b2) * twice);
    const double denominator =
        std::abs(1.0 + static_cast<double>(a1) * delay + static_cast<double>(a2) * twice);

    if (denominator == 0.0)
        return std::nullopt;

    return 20.0 * (std::log10(numerator) - std::log10(denominator));
}

std::optional<double> BiquadCoefficients::peak_db() const noexcept
{
    return peak_db({.sample_rate = units::Frequency{2.0}, .num_channels = 1}, units::Frequency{},
        units::Frequency{1.0});
}

std::optional<double> BiquadCoefficients::peak_db(pcm::StreamSpec spec, units::Frequency first,
    units::Frequency last) const noexcept
{
    if (!std::isfinite(spec.sample_rate.hz()) || spec.sample_rate.hz() <= 0.0 ||
        !std::isfinite(first.hz()) || !std::isfinite(last.hz()) || first.hz() < 0.0 ||
        last > spec.sample_rate / 2.0 || first > last)
        return std::nullopt;

    for (const double coefficient : {b0, b1, b2, a1, a2}) {
        if (!std::isfinite(coefficient))
            return std::nullopt;
    }

    if (b0 == 1.0 && b1 == a1 && b2 == a2)
        return 0.0;

    const auto low = response_db(spec, first);
    const auto high = response_db(spec, last);
    if (!low || !high)
        return std::nullopt;

    // |b0+b1 z^-1+b2 z^-2|^2 = A x^2+B x+C, with x=cos(w).
    const auto polynomial = [](long double first, long double middle, long double last) {
        return std::array{4.0L * first * last, 2.0L * middle * (first + last),
            (first - last) * (first - last) + middle * middle};
    };
    const auto n = polynomial(b0, b1, b2);
    const auto d = polynomial(1.0L, a1, a2);
    const long double a = n[0] * d[1] - n[1] * d[0];
    const long double b = 2.0L * (n[0] * d[2] - n[2] * d[0]);
    const long double c = n[1] * d[2] - n[2] * d[1];
    double peak = std::max(*low, *high);
    const auto inspect = [&](long double root) {
        if (!std::isfinite(root) || root <= -1.0L || root >= 1.0L)
            return;

        const units::Frequency frequency{std::acos(static_cast<double>(root)) *
            spec.sample_rate.hz() / (2.0 * std::numbers::pi)};
        if (frequency < first || frequency > last)
            return;

        const auto value = response_db(spec, frequency);

        if (value)
            peak = std::max(peak, *value);
    };

    if (a == 0.0L) {
        if (b != 0.0L)
            inspect(-c / b);
    } else {
        const long double discriminant = b * b - 4.0L * a * c;

        if (discriminant >= 0.0L) {
            const long double q = -0.5L * (b + std::copysign(std::sqrt(discriminant), b));
            inspect(q / a);

            if (q != 0.0L)
                inspect(c / q);
        }
    }

    return peak;
}

BiquadCoefficients BiquadCoefficients::peaking(pcm::StreamSpec spec, units::Frequency center,
    double quality, double gain_db) noexcept
{
    const double rate{spec.sample_rate.get<units::Hz>()};

    if (rate <= 0.0 || quality <= 0.0)
        return BiquadCoefficients{};

    // The peaking section of the audio EQ cookbook. Half the decibels go into `reach` because a
    // peak arrives at the gain while its skirts arrive at the square root of it.
    const double reach{std::pow(10.0, gain_db / 40.0)};
    const double angle{2.0 * std::numbers::pi * center.get<units::Hz>() / rate};
    const double width{std::sin(angle) / (2.0 * quality)};
    const double cosine{std::cos(angle)};

    // Everything is divided through by this, so that the section carries one number fewer.
    const double leading{1.0 + (width / reach)};

    return BiquadCoefficients{
        .b0 = (1.0 + (width * reach)) / leading,
        .b1 = -2.0 * cosine / leading,
        .b2 = (1.0 - (width * reach)) / leading,
        .a1 = -2.0 * cosine / leading,
        .a2 = (1.0 - (width / reach)) / leading,
    };
}

BiquadCoefficients BiquadCoefficients::design(pcm::StreamSpec spec,
    const EqualizerBand& band) noexcept
{
    if (band.kind == FilterKind::bell)
        return peaking(spec, band.frequency, band.quality, band.gain_db);

    const double rate = spec.sample_rate.hz();

    if (!std::isfinite(rate) || rate <= 0.0 || band.frequency.hz() <= 0.0 ||
        band.frequency.hz() >= rate / 2.0 || !std::isfinite(band.frequency.hz()) ||
        !std::isfinite(band.quality) || band.quality <= 0.0)
        return {};

    if (band.uses_gain() && band.gain_db == 0.0F)
        return {};

    const double angle = 2.0 * std::numbers::pi * band.frequency.hz() / rate;
    const double cosine = std::cos(angle);
    const double alpha = std::sin(angle) / (2.0 * band.quality);
    double b0{1.0}, b1{0.0}, b2{0.0};
    double a0{1.0}, a1{-2.0 * cosine}, a2{1.0 - alpha};

    switch (band.kind) {
    case FilterKind::low_pass:
        b0 = (1.0 - cosine) / 2.0;
        b1 = 1.0 - cosine;
        b2 = b0;
        a0 = 1.0 + alpha;
        break;
    case FilterKind::high_pass:
        b0 = (1.0 + cosine) / 2.0;
        b1 = -(1.0 + cosine);
        b2 = b0;
        a0 = 1.0 + alpha;
        break;
    case FilterKind::notch:
        b0 = 1.0;
        b1 = -2.0 * cosine;
        b2 = 1.0;
        a0 = 1.0 + alpha;
        break;
    case FilterKind::low_shelf:
    case FilterKind::high_shelf: {
        const double amplitude = std::pow(10.0, static_cast<double>(band.gain_db) / 40.0);
        const double root = 2.0 * std::sqrt(amplitude) * alpha;
        const double sum = amplitude + 1.0;
        const double difference = amplitude - 1.0;

        if (band.kind == FilterKind::low_shelf) {
            b0 = amplitude * (sum - difference * cosine + root);
            b1 = 2.0 * amplitude * (difference - sum * cosine);
            b2 = amplitude * (sum - difference * cosine - root);
            a0 = sum + difference * cosine + root;
            a1 = -2.0 * (difference + sum * cosine);
            a2 = sum + difference * cosine - root;
        } else {
            b0 = amplitude * (sum + difference * cosine + root);
            b1 = -2.0 * amplitude * (difference + sum * cosine);
            b2 = amplitude * (sum + difference * cosine - root);
            a0 = sum - difference * cosine + root;
            a1 = 2.0 * (difference - sum * cosine);
            a2 = sum - difference * cosine - root;
        }
        break;
    }
    default:
        return {};
    }

    return {.b0 = b0 / a0, .b1 = b1 / a0, .b2 = b2 / a0, .a1 = a1 / a0, .a2 = a2 / a0};
}

void Biquad::configure(BiquadCoefficients coefficients, std::size_t num_channels)
{
    coefficients_ = coefficients;
    num_channels_ = num_channels;

    // Cleared, not kept: what was being carried belonged to a stream that has ended.
    carried_.assign(num_channels, {});
}

void Biquad::retune(BiquadCoefficients coefficients) noexcept
{
    coefficients_ = coefficients;
}

void Biquad::rebuild(History& history) noexcept
{
    const auto& c = coefficients_;
    history.first = c.b1 * history.input + c.b2 * history.previous_input - c.a1 * history.output -
        c.a2 * history.previous_output;
    history.second = c.b2 * history.input - c.a2 * history.output;
}

void Biquad::observe_identity(std::span<const double> samples) noexcept
{
    if (num_channels_ == 0)
        return;

    coefficients_ = {};
    samples = samples.first(samples.size() - samples.size() % num_channels_);
    samples = samples.last(std::min(samples.size(), 2 * num_channels_));

    for (std::size_t frame = 0; frame < samples.size(); frame += num_channels_) {
        for (std::size_t channel = 0; channel < num_channels_; ++channel) {
            auto& history = carried_[channel];
            const double sample = samples[frame + channel];
            history.previous_input = history.previous_output = history.output;
            history.input = history.output = std::isfinite(sample) ? sample : 0.0;
            history.first = history.second = 0.0;
        }
    }
}

void Biquad::inherit_history(const Biquad& previous, double scale) noexcept
{
    if (num_channels_ != previous.num_channels_) {
        reset();
        return;
    }

    std::ranges::copy(previous.carried_, carried_.begin());
    const auto& c = coefficients_;
    const auto& old = previous.coefficients_;
    const bool unchanged =
        c.b0 == old.b0 && c.b1 == old.b1 && c.b2 == old.b2 && c.a1 == old.a1 && c.a2 == old.a2;

    for (auto& history : carried_) {
        history.input *= scale;
        history.previous_input *= scale;
        history.output *= scale;
        history.previous_output *= scale;

        if (unchanged) {
            history.first *= scale;
            history.second *= scale;
        } else {
            rebuild(history);
        }
    }
}

void Biquad::inherit_output(const Biquad& previous, double scale) noexcept
{
    if (num_channels_ != previous.num_channels_) {
        reset();
        return;
    }

    for (std::size_t channel = 0; channel < num_channels_; ++channel) {
        const auto& signal = previous.carried_[channel];
        auto& history = carried_[channel];
        history.input = history.output = signal.output * scale;
        history.previous_input = history.previous_output = signal.previous_output * scale;
        rebuild(history);
    }
}

void Biquad::reset() noexcept
{
    std::ranges::fill(carried_, History{});
}

void Biquad::process(std::span<float> samples) noexcept
{
    process_samples(samples);
}

void Biquad::process(std::span<double> samples) noexcept
{
    process_samples(samples);
}

void Biquad::process_channel(std::span<double> samples, std::size_t channel) noexcept
{
    process_samples(samples, channel);
}

template<typename Sample>
void Biquad::process_samples(std::span<Sample> samples,
    std::optional<std::size_t> selected) noexcept
{
    if (num_channels_ == 0 || (selected && *selected >= num_channels_))
        return;

    const auto first_channel = selected.value_or(0);
    const auto last_channel = selected ? *selected + 1 : num_channels_;
    const BiquadCoefficients used{coefficients_};

    // Frame by frame, so that which channel a sample belongs to is counted rather than divided
    // for.
    for (std::size_t frame = 0; frame + num_channels_ <= samples.size(); frame += num_channels_) {
        for (std::size_t channel = first_channel; channel < last_channel; ++channel) {
            auto& history = carried_[channel];
            double& first{history.first};
            double& second{history.second};

            const double sample{samples[frame + channel]};
            const double in{std::isfinite(sample) ? sample : 0.0};
            const double out{(used.b0 * in) + first};

            first = (used.b1 * in) - (used.a1 * out) + second;
            second = (used.b2 * in) - (used.a2 * out);

            history.previous_input = history.input;
            history.input = in;
            history.previous_output = history.output;
            history.output = out;

            samples[frame + channel] = static_cast<Sample>(out);
        }
    }
}

} // namespace wiola::audio
