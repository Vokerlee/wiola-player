/**
 * @file
 * @brief Playback device fed by a single-producer ring buffer.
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

#include <wiola/audio/output.hpp>
#include <wiola/audio/render_clock.hpp>
#include <wiola/audio/source.hpp>
#include <wiola/media/stream_spec.hpp>

#include <atomic>
#include <cstddef>
#include <memory>
#include <span>

namespace wiola::audio {

/**
 * What the output is doing.
 *
 * This is observed rather than remembered: whether a device is still running is the audio stack's
 * answer, not ours, and it can change without anyone here asking for it. A device that fails
 * under us therefore shows up as `stopped` on the next look.
 */
enum class DeviceState {
    closed,
    stopped,
    running,
};

/**
 * Default system output.
 *
 * The device callback runs on a real-time thread owned by the backend and does nothing but ask
 * the source for frames, so a source that allocates, locks, blocks or throws must not be given
 * to a device.
 */
class Device final : public Output {
public:
    /// Takes what it plays, which outlives the device and decides the format the output opens in.
    explicit Device(Source& source);

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&&) = delete;
    Device& operator=(Device&&) = delete;
    ~Device();

    /// What the output is doing, asked of the audio stack each time.
    [[nodiscard]] DeviceState state() const noexcept;

    /// Whether the callback is being called. Shorthand for `state() == DeviceState::running`.
    [[nodiscard]] bool running() const noexcept override;

    /// Callback material count and estimated buffer drain; presentation is unavailable because
    /// miniaudio's portable device API does not expose a hardware presentation cursor.
    [[nodiscard]] OutputProgress progress() const noexcept override;

    /// Callbacks requiring silence padding, including starvation and final drain padding.
    [[nodiscard]] std::size_t num_padded_callbacks() const noexcept;

    [[nodiscard]] pcm::StreamSpec spec() const noexcept;

private:
    /// Driving it is the control's; these are what it drives.
    [[nodiscard]] bool start() noexcept override;
    void stop() noexcept override;
    void reset_stream() noexcept override;

    struct Backend;

    void render(std::span<float> output) noexcept;

    pcm::StreamSpec spec_{};
    Source& source_;
    std::atomic<std::size_t> num_padded_callbacks_{0};
    RenderClock clock_;
    std::unique_ptr<Backend> backend_;
};

} // namespace wiola::audio
