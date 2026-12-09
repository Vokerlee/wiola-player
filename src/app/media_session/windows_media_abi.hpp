/**
 * @file
 * @brief Operating system media-session integration.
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

#include <cstdint>
#include <inspectable.h>
#include <winstring.h>

// Driver-local ABI declarations for SDKs (including MinGW) without Windows.Media interfaces.
// Method order/types and IDs follow Microsoft's windows.media.h. No vtable slot arithmetic.
namespace wiola::app::smtc {

inline constexpr GUID controls_id{
    0x99fa3ff4, 0x1742, 0x42a6, {0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec}
};
inline constexpr GUID button_handler_id{
    0x0557e996, 0x7b23, 0x5bae, {0xaa, 0x81, 0xea, 0x0d, 0x67, 0x11, 0x43, 0xa4}
};
inline constexpr GUID agile_id{
    0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}
};

enum class PlaybackStatus : std::int32_t {
    closed,
    changing,
    stopped,
    playing,
    paused,
};
enum class PlaybackType : std::int32_t {
    unknown,
    music,
    video,
    image,
};
enum class Button : std::int32_t {
    play,
    pause,
    stop,
    record,
    fast_forward,
    rewind,
    next,
    previous,
    channel_up,
    channel_down,
};
using Boolean = unsigned char;
using Token = std::int64_t;

struct MusicProperties : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Title(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Title(HSTRING) = 0;
};

struct DisplayUpdater : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Type(PlaybackType*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Type(PlaybackType) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AppMediaId(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AppMediaId(HSTRING) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Thumbnail(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Thumbnail(IInspectable*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MusicProperties(MusicProperties**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_VideoProperties(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ImageProperties(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE CopyFromFileAsync(PlaybackType, IInspectable*,
        IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearAll() = 0;
    virtual HRESULT STDMETHODCALLTYPE Update() = 0;
};

struct ButtonArgs : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Button(Button*) = 0;
};

struct Controls;

struct ButtonHandler : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(Controls*, ButtonArgs*) = 0;
};

struct Controls : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackStatus(PlaybackStatus*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_PlaybackStatus(PlaybackStatus) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DisplayUpdater(DisplayUpdater**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SoundLevel(std::int32_t*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPlayEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsPlayEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsStopEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsStopEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPauseEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsPauseEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRecordEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsRecordEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsFastForwardEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsFastForwardEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRewindEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsRewindEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPreviousEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsPreviousEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsNextEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsNextEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsChannelUpEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsChannelUpEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsChannelDownEnabled(Boolean*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsChannelDownEnabled(Boolean) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ButtonPressed(ButtonHandler*, Token*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ButtonPressed(Token) = 0;
};

} // namespace wiola::app::smtc
