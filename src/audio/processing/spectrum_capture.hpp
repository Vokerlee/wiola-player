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

#pragma once

#include <wiola/audio/stage.hpp>
#include <wiola/media/stream_spec.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace wiola::audio {

struct SpectrumWindow {
    pcm::StreamSpec spec{};
    std::uint64_t epoch{0};
    std::uint64_t sequence{0};
    std::vector<float> samples;
};

/// One immutable-shape stream's bounded producer/consumer channel. The worker owns its copy;
/// capture never waits for it. Retaining a feed safely spans stopped stream reconfiguration.
class SpectrumFeed {
public:
    static constexpr std::size_t window_frames{8192};
    static constexpr std::size_t hop_frames{window_frames / 4};

    explicit SpectrumFeed(pcm::StreamSpec spec);
    ~SpectrumFeed();
    SpectrumFeed(const SpectrumFeed&) = delete;
    SpectrumFeed& operator=(const SpectrumFeed&) = delete;

    /// Single analysis consumer; copying/allocation is allowed on that worker thread.
    [[nodiscard]] bool take_latest(SpectrumWindow& destination);
    [[nodiscard]] std::uint64_t epoch() const noexcept;

private:
    friend class SpectrumCapture;
    void push(std::span<const float> samples, std::uint64_t subscription) noexcept;
    void reset() noexcept;
    void invalidate() noexcept;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Transparent Stage placed before/after EQ. Control owns configuration and subscription;
/// the render role only copies frames into preallocated storage and exchanges slot indices.
class SpectrumCapture final : public Stage {
public:
    SpectrumCapture();
    ~SpectrumCapture() override;
    void set_enabled(bool enabled) noexcept;
    [[nodiscard]] std::shared_ptr<SpectrumFeed> feed() const noexcept;
    void process(std::span<float> samples) noexcept override;
    void reset() noexcept override;

private:
    [[nodiscard]] std::unique_ptr<Preparation> prepare_change(pcm::StreamSpec spec) override;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::audio
