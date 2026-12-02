/**
 * @file
 * @brief Private FFmpeg input ownership over an independent ByteStream.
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

#include "input.hpp"
#include "qualification.hpp"

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
}

#include <cerrno>
#include <cstdio>
#include <limits>
#include <string_view>

namespace wiola::codec::ffmpeg {

namespace {

constexpr int io_buffer_size{16 * 1024};
constexpr std::int64_t probe_bytes{256 * 1024};
constexpr std::int64_t probe_time{1000000};

media::Error failure(media::ErrorCategory category, const char* detail)
{
    return media::Error{.category = category, .detail = detail};
}

std::optional<pcm::ChannelLayout> semantic_channel_layout(const AVChannelLayout& layout)
{
    if (layout.nb_channels == 1 &&
        (layout.order == AV_CHANNEL_ORDER_UNSPEC ||
            (layout.order == AV_CHANNEL_ORDER_NATIVE && layout.u.mask == AV_CH_LAYOUT_MONO)))
        return pcm::ChannelLayout::mono;

    if (layout.nb_channels == 2 &&
        (layout.order == AV_CHANNEL_ORDER_UNSPEC ||
            (layout.order == AV_CHANNEL_ORDER_NATIVE && layout.u.mask == AV_CH_LAYOUT_STEREO)))
        return pcm::ChannelLayout::stereo;

    if (layout.order == AV_CHANNEL_ORDER_NATIVE && layout.u.mask == AV_CH_LAYOUT_5POINT1)
        return pcm::ChannelLayout::five_point_one_side;

    if (layout.order == AV_CHANNEL_ORDER_NATIVE && layout.u.mask == AV_CH_LAYOUT_5POINT1_BACK)
        return pcm::ChannelLayout::five_point_one_back;

    return std::nullopt;
}

bool has_exact_sample_count(AVCodecID codec)
{
    switch (codec) {
    case AV_CODEC_ID_ALAC:
    case AV_CODEC_ID_APE:
    case AV_CODEC_ID_FLAC:
    case AV_CODEC_ID_TTA:
    case AV_CODEC_ID_WAVPACK:
    case AV_CODEC_ID_PCM_ALAW:
    case AV_CODEC_ID_PCM_MULAW:
    case AV_CODEC_ID_PCM_S8:
    case AV_CODEC_ID_PCM_U8:
    case AV_CODEC_ID_PCM_S16LE:
    case AV_CODEC_ID_PCM_S16BE:
    case AV_CODEC_ID_PCM_S24LE:
    case AV_CODEC_ID_PCM_S24BE:
    case AV_CODEC_ID_PCM_S32LE:
    case AV_CODEC_ID_PCM_S32BE:
    case AV_CODEC_ID_PCM_F32LE:
    case AV_CODEC_ID_PCM_F32BE:
    case AV_CODEC_ID_PCM_F64LE:
    case AV_CODEC_ID_PCM_F64BE:
        return true;
    default:
        return false;
    }
}

} // namespace

FfmpegInput::FfmpegInput(std::unique_ptr<media::ByteStream> stream,
    const media::OperationContext& context) noexcept
    : stream_{std::move(stream)}
    , context_{context}
{
}

media::Result<std::unique_ptr<FfmpegInput>>
FfmpegInput::open(std::unique_ptr<media::ByteStream> stream, const media::OperationContext& context)
{
    if (!stream)
        return media::unexpected{failure(media::ErrorCategory::unreadable, "missing byte stream")};

    if (context.stop_reason() != media::StopReason::none)
        return media::unexpected{context.error()};

    auto input{std::unique_ptr<FfmpegInput>{new FfmpegInput{std::move(stream), context}}};
    auto initialized{input->initialize()};

    if (!initialized)
        return media::unexpected{initialized.error()};

    return input;
}

media::Result<void> FfmpegInput::initialize()
{
    auto measured{measure_size()};

    if (!measured)
        return measured;

    format_ = avformat_alloc_context();

    if (!format_)
        return media::unexpected{
            failure(media::ErrorCategory::unreadable, "FFmpeg input allocation failed")};

    auto* buffer{static_cast<unsigned char*>(av_malloc(io_buffer_size))};

    if (buffer)
        io_ = avio_alloc_context(buffer, io_buffer_size, 0, this, &FfmpegInput::read, nullptr,
            &FfmpegInput::seek);

    if (!buffer || !io_) {
        av_free(buffer);

        return media::unexpected{
            failure(media::ErrorCategory::unreadable, "FFmpeg I/O allocation failed")};
    }

    format_->pb = io_;
    format_->flags |= AVFMT_FLAG_CUSTOM_IO;
    format_->probesize = probe_bytes;
    format_->max_analyze_duration = probe_time;
    format_->io_open = &FfmpegInput::reject_secondary_open;
    format_->interrupt_callback =
        AVIOInterruptCB{.callback = &FfmpegInput::interrupted, .opaque = this};

    const int opened{avformat_open_input(&format_, "", nullptr, nullptr)};

    if (opened < 0) {
        if (context_.stop_reason() != media::StopReason::none)
            return media::unexpected{context_.error()};

        if (io_error_)
            return media::unexpected{*io_error_};

        return media::unexpected{
            failure(media::ErrorCategory::not_mine, "FFmpeg did not recognize the input")};
    }

    return {};
}

media::Result<void> FfmpegInput::measure_size()
{
    auto original{stream_->tell(context_)};

    if (!original)
        return media::unexpected{original.error()};

    auto end{stream_->seek(0, media::SeekOrigin::end, context_)};

    if (!end)
        return media::unexpected{end.error()};

    auto measured{stream_->tell(context_)};

    if (!measured)
        return media::unexpected{measured.error()};

    auto restored{
        stream_->seek(static_cast<std::int64_t>(*original), media::SeekOrigin::start, context_)};

    if (!restored)
        return media::unexpected{restored.error()};

    if (*measured > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        return media::unexpected{
            failure(media::ErrorCategory::seek_failed, "input exceeds FFmpeg offsets")};

    size_ = *measured;

    return {};
}

FfmpegInput::~FfmpegInput()
{
    if (format_)
        avformat_close_input(&format_);

    if (io_) {
        av_freep(&io_->buffer);
        avio_context_free(&io_);
    }
}

media::Result<FfmpegStreamFacts> FfmpegInput::inspect(StreamInfoReader read_stream_info)
{
    if (context_.stop_reason() != media::StopReason::none)
        return media::unexpected{context_.error()};

    if (!read_stream_info)
        read_stream_info = avformat_find_stream_info;

    if (read_stream_info(format_, nullptr) < 0) {
        if (context_.stop_reason() != media::StopReason::none)
            return media::unexpected{context_.error()};

        if (io_error_)
            return media::unexpected{*io_error_};

        return media::unexpected{
            failure(media::ErrorCategory::damaged, "FFmpeg stream inspection failed")};
    }

    AVStream* selected{nullptr};
    bool saw_audio{false};

    for (unsigned int index{0}; index < format_->nb_streams; ++index) {
        AVStream* candidate{format_->streams[index]};
        const AVCodecParameters* parameters{candidate->codecpar};

        if (parameters->codec_type != AVMEDIA_TYPE_AUDIO)
            continue;

        saw_audio = true;

        const AVCodec* decoder{avcodec_find_decoder(parameters->codec_id)};
        const char* profile{
            decoder ? avcodec_profile_name(parameters->codec_id, parameters->profile) : nullptr};

        if (!decoder || parameters->sample_rate <= 0 ||
            !semantic_channel_layout(parameters->ch_layout) ||
            !is_qualified(format_->iformat->name, avcodec_get_name(parameters->codec_id),
                profile ? profile : ""))
            continue;

        if (!selected ||
            (!(selected->disposition & AV_DISPOSITION_DEFAULT) &&
                (candidate->disposition & AV_DISPOSITION_DEFAULT)))
            selected = candidate;
    }

    if (!selected)
        return media::unexpected{failure(media::ErrorCategory::unsupported,
            saw_audio ? "no supported audio stream or channel layout"
                      : "input contains no audio stream")};

    const AVCodecParameters* parameters{selected->codecpar};
    const auto channel_layout{semantic_channel_layout(parameters->ch_layout)};
    pcm::StreamSpec spec{.sample_rate = units::Frequency{parameters->codec_id == AV_CODEC_ID_OPUS
                                 ? 48000.0
                                 : static_cast<double>(parameters->sample_rate)},
        .num_channels = static_cast<std::size_t>(parameters->ch_layout.nb_channels),
        .channel_layout = *channel_layout};
    std::optional<pcm::Frames> length;
    AVRational time_base{selected->time_base};
    std::int64_t duration{selected->duration};

    if (duration == AV_NOPTS_VALUE && format_->duration != AV_NOPTS_VALUE) {
        duration = format_->duration;
        time_base = AV_TIME_BASE_Q;
    }

    if (duration != AV_NOPTS_VALUE && duration >= 0 && av_q2d(time_base) > 0.0) {
        const double seconds{static_cast<double>(duration) * av_q2d(time_base)};
        length = spec.checked_frames_at(units::Time{seconds});
    }

    const bool exact_mp4_aac{parameters->codec_id == AV_CODEC_ID_AAC &&
        selected->duration != AV_NOPTS_VALUE &&
        std::string_view{format_->iformat->name} == "mov,mp4,m4a,3gp,3g2,mj2"};
    const bool exact_length{has_exact_sample_count(parameters->codec_id) || exact_mp4_aac};

    return FfmpegStreamFacts{
        .stream_index = static_cast<std::size_t>(selected->index),
        .output = media::DecoderStreamInfo{.spec = spec,
                                           .length = length,
                                           .length_accuracy = length
                ? (exact_length ? media::LengthAccuracy::exact : media::LengthAccuracy::estimated)
                : media::LengthAccuracy::unknown,
                                           .seekable = format_->pb->seekable != 0}
    };
}

void FfmpegInput::remember_exception(media::ErrorCategory category) noexcept
{
    // This runs across a C ABI, including when the stream failed to allocate.
    // Empty diagnostic storage needs no allocation; preserve the first failure.
    if (!io_error_)
        io_error_.emplace(media::Error{.category = category, .detail = {}});
}

int FfmpegInput::read(void* opaque, unsigned char* output, int size) noexcept
{
    return static_cast<FfmpegInput*>(opaque)->read(output, size);
}

int FfmpegInput::read(unsigned char* output, int size) noexcept
{
    if (!output || size < 0)
        return AVERROR(EINVAL);

    try {
        auto count{
            stream_->read({reinterpret_cast<std::byte*>(output), static_cast<std::size_t>(size)},
                context_)};

        if (!count) {
            if (!io_error_)
                io_error_ = std::move(count.error());
            return AVERROR(EIO);
        }

        return *count == 0 ? AVERROR_EOF : static_cast<int>(*count);
    } catch (...) {
        remember_exception(media::ErrorCategory::read_failed);
        return AVERROR(EIO);
    }
}

std::int64_t FfmpegInput::seek(void* opaque, std::int64_t offset, int origin) noexcept
{
    return static_cast<FfmpegInput*>(opaque)->seek(offset, origin);
}

std::int64_t FfmpegInput::seek(std::int64_t offset, int origin) noexcept
{
    if (origin & AVSEEK_SIZE)
        return static_cast<std::int64_t>(size_);

    origin &= ~AVSEEK_FORCE;

    const std::optional<media::SeekOrigin> mapped{origin == SEEK_SET
            ? std::optional{media::SeekOrigin::start}
            : origin == SEEK_CUR ? std::optional{media::SeekOrigin::current}
            : origin == SEEK_END ? std::optional{media::SeekOrigin::end}
                                 : std::nullopt};

    if (!mapped)
        return AVERROR(EINVAL);

    try {
        auto moved{stream_->seek(offset, *mapped, context_)};

        if (!moved) {
            if (!io_error_)
                io_error_ = std::move(moved.error());
            return AVERROR(EIO);
        }

        auto position{stream_->tell(context_)};

        if (!position) {
            if (!io_error_)
                io_error_ = std::move(position.error());
            return AVERROR(EIO);
        }

        if (*position > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            return AVERROR(EOVERFLOW);

        return static_cast<std::int64_t>(*position);
    } catch (...) {
        remember_exception(media::ErrorCategory::seek_failed);
        return AVERROR(EIO);
    }
}

int FfmpegInput::interrupted(void* opaque) noexcept
{
    const auto* input{static_cast<const FfmpegInput*>(opaque)};
    return input->context_.stop_reason() == media::StopReason::none ? 0 : 1;
}

int FfmpegInput::reject_secondary_open(AVFormatContext*, AVIOContext**, const char*, int,
    AVDictionary**) noexcept
{
    return AVERROR(EACCES);
}

} // namespace wiola::codec::ffmpeg
