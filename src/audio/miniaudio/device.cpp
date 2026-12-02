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

#include "device.hpp"

#include <miniaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>

namespace wiola::audio {

namespace {

void set_channel_map(const pcm::StreamSpec& spec, ma_channel* map) noexcept
{
    switch (spec.channel_layout) {
    case pcm::ChannelLayout::mono:
        map[0] = MA_CHANNEL_MONO;
        break;
    case pcm::ChannelLayout::stereo:
        map[0] = MA_CHANNEL_FRONT_LEFT;
        map[1] = MA_CHANNEL_FRONT_RIGHT;
        break;
    case pcm::ChannelLayout::five_point_one_side: {
        constexpr ma_channel channels[]{MA_CHANNEL_FRONT_LEFT, MA_CHANNEL_FRONT_RIGHT,
            MA_CHANNEL_FRONT_CENTER, MA_CHANNEL_LFE, MA_CHANNEL_SIDE_LEFT, MA_CHANNEL_SIDE_RIGHT};
        std::ranges::copy(channels, map);
        break;
    }
    case pcm::ChannelLayout::five_point_one_back: {
        constexpr ma_channel channels[]{MA_CHANNEL_FRONT_LEFT, MA_CHANNEL_FRONT_RIGHT,
            MA_CHANNEL_FRONT_CENTER, MA_CHANNEL_LFE, MA_CHANNEL_BACK_LEFT, MA_CHANNEL_BACK_RIGHT};
        std::ranges::copy(channels, map);
        break;
    }
    case pcm::ChannelLayout::unspecified:
        break;
    }
}

} // namespace

struct Device::Backend {
    ma_device handle{};
    bool initialized{false};
    RenderClock::Duration buffering{};
};

Device::Device(Source& source)
    : spec_{source.spec()}
    , source_{source}
    , backend_{std::make_unique<Backend>()}
{
    const double rate = spec_.sample_rate.hz();
    if (!spec_.valid() || spec_.num_channels > MA_MAX_CHANNELS || rate < 1.0 ||
        rate > static_cast<double>(std::numeric_limits<ma_uint32>::max()) ||
        std::trunc(rate) != rate)
        throw std::invalid_argument{
            "miniaudio requires representable integral Hz and channel counts"};
}

Device::~Device()
{
    stop();

    if (backend_->initialized)
        ma_device_uninit(&backend_->handle);
}

void Device::render(std::span<float> output) noexcept
{
    const std::size_t num_rendered{std::min(source_.render(output), output.size())};

    const auto block_time = RenderClock::buffering_duration(std::chrono::duration<double>{
        spec_.time_per(spec_.frames_per(output.size())).seconds()});
    clock_.record(spec_.frames_per(num_rendered), RenderClock::Clock::now(),
        std::max(backend_->buffering, block_time));

    if (num_rendered < output.size()) {
        // Padding advances device time without advancing the material coordinate.
        std::ranges::fill(output.subspan(num_rendered), 0.0F);
        num_padded_callbacks_.fetch_add(1, std::memory_order_relaxed);
    }
}

bool Device::start() noexcept
{
    if (backend_->initialized)
        return ma_device_start(&backend_->handle) == MA_SUCCESS;

    ma_device_config config{ma_device_config_init(ma_device_type_playback)};
    ma_channel channel_map[MA_MAX_CHANNELS]{};

    config.playback.format = ma_format_f32;
    config.playback.channels = static_cast<ma_uint32>(spec_.num_channels);
    set_channel_map(spec_, channel_map);
    config.playback.pChannelMap = channel_map;
    config.sampleRate = static_cast<ma_uint32>(spec_.sample_rate.get<units::Hz>());
    config.pUserData = this;
    config.dataCallback = [](ma_device* handle, void* output, const void*, ma_uint32 num_frames) {
        auto* device = static_cast<Device*>(handle->pUserData);
        const std::size_t num_samples{device->spec_.samples_per(pcm::Frames{num_frames})};
        device->render(std::span<float>{static_cast<float*>(output), num_samples});
    };

    if (ma_device_init(nullptr, &config, &backend_->handle) != MA_SUCCESS)
        return false;

    const auto& playback = backend_->handle.playback;
    // Include all negotiated backend periods and the callback currently being filled.
    // This is a portable estimate, not a hardware presentation measurement.
    if (playback.internalSampleRate != 0) {
        const double frames = static_cast<double>(playback.internalPeriodSizeInFrames) *
                (static_cast<double>(playback.internalPeriods) + 1.0) +
            static_cast<double>(
                ma_data_converter_get_output_latency(&backend_->handle.playback.converter)
            );
        backend_->buffering = RenderClock::buffering_duration(std::chrono::duration<double>{
            frames / playback.internalSampleRate});
    }

    if (ma_device_start(&backend_->handle) != MA_SUCCESS) {
        ma_device_uninit(&backend_->handle);
        return false;
    }

    backend_->initialized = true;

    return true;
}

void Device::stop() noexcept
{
    // miniaudio's stop waits for the data callback to return, satisfying Output's source-lifetime
    // guarantee rather than merely asking the backend to stop at some later time.
    if (running())
        ma_device_stop(&backend_->handle);
}

void Device::reset_stream() noexcept
{
    // ma_device_stop clears its callback caches; reset the initialized converter's
    // resampling history too, without reopening the negotiated device.
    if (backend_->initialized)
        static_cast<void>(ma_data_converter_reset(&backend_->handle.playback.converter));

    source_.reset();
    clock_.discard();
}

DeviceState Device::state() const noexcept
{
    if (!backend_->initialized)
        return DeviceState::closed;

    return ma_device_is_started(&backend_->handle) == MA_TRUE ? DeviceState::running
                                                              : DeviceState::stopped;
}

bool Device::running() const noexcept
{
    return state() == DeviceState::running;
}

OutputProgress Device::progress() const noexcept
{
    return clock_.progress(RenderClock::Clock::now());
}

std::size_t Device::num_padded_callbacks() const noexcept
{
    return num_padded_callbacks_.load(std::memory_order_relaxed);
}

pcm::StreamSpec Device::spec() const noexcept
{
    return spec_;
}

} // namespace wiola::audio
