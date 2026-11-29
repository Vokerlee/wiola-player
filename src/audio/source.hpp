/**
 * @file
 * @brief What frames are pulled from.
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

#include <wiola/media/stream_spec.hpp>

#include <cstddef>
#include <span>

namespace wiola::audio {

/// Frames on demand, in one format, interleaved. How long they last is not part of this.
class Source {
public:
    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;
    Source(Source&&) = delete;
    Source& operator=(Source&&) = delete;

    virtual ~Source() = default;

    /// Fills whole frames and returns how many samples were written, never more than the span.
    /// A short return requests silence padding for this callback, not a terminal EOF decision. This
    /// is a bounded, nonthrowing, real-time callback contract: no allocation, locks, file I/O, or
    /// destruction may be reachable from it. Decoder reads stay on the separate worker-owned codec
    /// interface.
    virtual std::size_t render(std::span<float> interleaved) noexcept = 0;

    /// Discard discontinuity history after callbacks stop; preserve format and authored settings.
    /// It does not move the source position or replace its binding. Bounded, nonthrowing and
    /// allocation-free; the output's stopped permission owns this call.
    virtual void reset() noexcept { }

    /// The format the frames are in. Fixed for the source's lifetime.
    [[nodiscard]] virtual pcm::StreamSpec spec() const noexcept = 0;

protected:
    Source() = default;
};

} // namespace wiola::audio
