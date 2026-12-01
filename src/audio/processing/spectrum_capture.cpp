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

#include "latest_buffer.hpp"
#include "spectrum_capture.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <stdexcept>
#include <utility>

namespace wiola::audio {

struct SpectrumFeed::Impl {
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

    explicit Impl(pcm::StreamSpec format)
        : spec{format}
        , slots{make_slots(format)}
        , ring(spec.samples_per(pcm::Frames{window_frames}))
    {
    }

    static std::array<SpectrumWindow, 3> make_slots(pcm::StreamSpec spec)
    {
        const auto size = spec.checked_samples_per(pcm::Frames{window_frames});

        if (!size)
            throw std::invalid_argument{"invalid spectrum stream shape"};

        std::array<SpectrumWindow, 3> result;

        for (auto& slot : result) {
            slot.spec = spec;
            slot.samples.resize(*size);
        }

        return result;
    }

    const pcm::StreamSpec spec;
    LatestBuffer<SpectrumWindow> slots;
    std::vector<float> ring;
    std::size_t position{0};
    std::size_t filled{0};
    std::size_t until_publish{hop_frames};
    std::uint64_t sequence{0};
    std::uint64_t consumed{0};
    std::atomic<std::uint64_t> epoch{1};
    std::uint64_t subscription{0};
    std::uint64_t capture_epoch{1};
};

SpectrumFeed::SpectrumFeed(pcm::StreamSpec spec)
    : impl_{std::make_unique<Impl>(spec)}
{
}

SpectrumFeed::~SpectrumFeed() = default;

std::uint64_t SpectrumFeed::epoch() const noexcept
{
    return impl_->epoch.load(std::memory_order_acquire);
}

void SpectrumFeed::reset() noexcept
{
    impl_->position = 0;
    impl_->filled = 0;
    impl_->until_publish = hop_frames;
    impl_->capture_epoch = impl_->epoch.fetch_add(1, std::memory_order_acq_rel) + 1;
}

void SpectrumFeed::invalidate() noexcept
{
    impl_->epoch.fetch_add(1, std::memory_order_release);
}

void SpectrumFeed::push(std::span<const float> samples, std::uint64_t subscription) noexcept
{
    auto& state = *impl_;

    if (subscription != state.subscription || state.capture_epoch != epoch()) {
        reset();
        state.subscription = subscription;
    }

    if ((subscription & 1U) == 0)
        return;

    const auto channels = state.spec.num_channels;

    for (std::size_t offset = 0; offset + channels <= samples.size(); offset += channels) {
        std::copy_n(samples.begin() + offset, channels,
            state.ring.begin() + state.position * channels);
        state.position = (state.position + 1) % window_frames;
        state.filled = std::min(state.filled + 1, window_frames);

        if (--state.until_publish != 0)
            continue;

        state.until_publish = hop_frames;

        if (state.filled < window_frames)
            continue;

        auto& slot = state.slots.writing();
        const auto split = state.position * channels;
        const auto last =
            std::copy(state.ring.begin() + split, state.ring.end(), slot.samples.begin());
        std::copy(state.ring.begin(), state.ring.begin() + split, last);
        slot.epoch = state.capture_epoch;
        slot.sequence = ++state.sequence;
        state.slots.publish();
    }
}

bool SpectrumFeed::take_latest(SpectrumWindow& destination)
{
    const auto& slot = impl_->slots.acquire();

    if (slot.sequence == 0 || slot.sequence == impl_->consumed || slot.epoch != epoch())
        return false;

    destination = slot;
    impl_->consumed = slot.sequence;

    return destination.epoch == epoch();
}

struct SpectrumCapture::Impl {
    struct Prepared final : Stage::Preparation {
        Prepared(Impl& target, pcm::StreamSpec spec)
            : owner{target}
            , candidate{std::make_shared<SpectrumFeed>(spec)}
        {
        }

        void activate() noexcept override
        {
            owner.active.swap(candidate);
            owner.visible.store(owner.active, std::memory_order_release);
        }

        Impl& owner;
        std::shared_ptr<SpectrumFeed> candidate;
    };

    std::atomic<std::uint64_t> subscription{0};
    std::shared_ptr<SpectrumFeed> active;
    std::atomic<std::shared_ptr<SpectrumFeed>> visible;
};

SpectrumCapture::SpectrumCapture()
    : impl_{std::make_unique<Impl>()}
{
}

SpectrumCapture::~SpectrumCapture() = default;

void SpectrumCapture::set_enabled(bool enabled) noexcept
{
    auto current = impl_->subscription.load(std::memory_order_relaxed);

    while (((current & 1U) != 0) != enabled) {
        const auto next = ((current + 2) & ~std::uint64_t{1}) | (enabled ? 1U : 0U);
        if (impl_->subscription.compare_exchange_weak(current, next, std::memory_order_release,
                std::memory_order_relaxed)) {
            // Invalidate pending/held windows immediately, even while rendering is stopped.
            // Only the renderer clears its ring; in-flight windows retain their original epoch.
            if (const auto visible = feed())
                visible->invalidate();
            return;
        }
    }
}

std::shared_ptr<SpectrumFeed> SpectrumCapture::feed() const noexcept
{
    return impl_->visible.load(std::memory_order_acquire);
}

std::unique_ptr<Stage::Preparation> SpectrumCapture::prepare_change(pcm::StreamSpec spec)
{
    return std::make_unique<Impl::Prepared>(*impl_, spec);
}

void SpectrumCapture::process(std::span<float> samples) noexcept
{
    if (impl_->active)
        impl_->active->push(samples, impl_->subscription.load(std::memory_order_acquire));
}

void SpectrumCapture::reset() noexcept
{
    if (impl_->active)
        impl_->active->reset();
}

} // namespace wiola::audio
