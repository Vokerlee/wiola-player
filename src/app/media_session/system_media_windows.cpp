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

#include "system_media.hpp"
#include "windows_media_abi.hpp"

#include <wrl/client.h>

#include <atomic>
#include <limits>
#include <roapi.h>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <systemmediatransportcontrolsinterop.h>
#include <utility>
#include <windows.h>

namespace wiola::app {
namespace {

using Microsoft::WRL::ComPtr;

void checked(HRESULT result)
{
    if (FAILED(result))
        throw std::system_error{static_cast<int>(result), std::system_category(),
            "Windows system media session"};
}

class Apartment final {
public:
    Apartment()
        : result_{RoInitialize(RO_INIT_SINGLETHREADED)}
    {
        // Qt may already own a different COM apartment. Reuse it without balancing its count.
        if (result_ != RPC_E_CHANGED_MODE)
            checked(result_);
    }

    ~Apartment()
    {
        if (SUCCEEDED(result_))
            RoUninitialize();
    }

private:
    HRESULT result_;
};

class HString final {
public:
    explicit HString(std::wstring_view value)
    {
        if (value.size() > std::numeric_limits<UINT32>::max())
            throw std::length_error{"System media title too long"};
        checked(WindowsCreateString(value.data(), static_cast<UINT32>(value.size()), &value_));
    }

    ~HString() { WindowsDeleteString(value_); }

    HString(const HString&) = delete;
    HString& operator=(const HString&) = delete;

    [[nodiscard]] HSTRING get() const noexcept { return value_; }

private:
    HSTRING value_{};
};

std::wstring wide_title(std::string_view text)
{
    if (text.empty())
        return L"Wiola Player";
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::length_error{"System media title too long"};
    const int size = static_cast<int>(text.size());
    const int length =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
    if (!length)
        throw std::system_error{static_cast<int>(GetLastError()), std::system_category()};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, result.data(),
            length))
        throw std::system_error{static_cast<int>(GetLastError()), std::system_category()};
    return result;
}

class ButtonHandler final : public smtc::ButtonHandler {
public:
    explicit ButtonHandler(std::shared_ptr<MediaCommandInbox> inbox)
        : inbox_{std::move(inbox)}
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** result) override
    {
        if (!result)
            return E_POINTER;
        *result = nullptr;
        if (id != IID_IUnknown && id != smtc::agile_id && id != smtc::button_handler_id)
            return E_NOINTERFACE;
        *result = static_cast<smtc::ButtonHandler*>(this);
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const auto count = --references_;
        if (!count)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(smtc::Controls*, smtc::ButtonArgs* args) override
    {
        if (!args)
            return E_POINTER;
        smtc::Button button{};
        const auto result = args->get_Button(&button);
        if (FAILED(result))
            return result;
        std::optional<MediaCommand> command;
        switch (button) {
        case smtc::Button::play:
            command = MediaCommand::play;
            break;
        case smtc::Button::pause:
            command = MediaCommand::pause;
            break;
        case smtc::Button::stop:
            command = MediaCommand::stop;
            break;
        case smtc::Button::next:
            command = MediaCommand::next;
            break;
        case smtc::Button::previous:
            command = MediaCommand::previous;
            break;
        default:
            break;
        }
        if (command)
            static_cast<void>(inbox_->push(*command));
        return S_OK;
    }

private:
    std::atomic<ULONG> references_{1};
    std::shared_ptr<MediaCommandInbox> inbox_;
};

class WindowsMediaSession final : public SystemMediaSession {
public:
    WindowsMediaSession(std::uintptr_t window, std::shared_ptr<MediaCommandInbox> inbox)
    {
        const HString name{L"Windows.Media.SystemMediaTransportControls"};
        ComPtr<ISystemMediaTransportControlsInterop> factory;
        checked(RoGetActivationFactory(name.get(), __uuidof(ISystemMediaTransportControlsInterop),
            reinterpret_cast<void**>(factory.GetAddressOf())));
        checked(factory->GetForWindow(reinterpret_cast<HWND>(window), smtc::controls_id,
            reinterpret_cast<void**>(controls_.GetAddressOf())));

        checked(controls_->put_IsEnabled(false));
        checked(controls_->put_IsPlayEnabled(true));
        checked(controls_->put_IsPauseEnabled(true));
        checked(controls_->put_IsStopEnabled(true));
        checked(controls_->put_IsNextEnabled(true));
        checked(controls_->put_IsPreviousEnabled(true));
        checked(controls_->get_DisplayUpdater(updater_.GetAddressOf()));

        handler_.Attach(new ButtonHandler(std::move(inbox)));
        checked(controls_->add_ButtonPressed(handler_.Get(), &token_));
    }

    ~WindowsMediaSession() override
    {
        // Revocation and disabling do not call the player; a late callback owns only a closed
        // inbox.
        controls_->remove_ButtonPressed(token_);
        controls_->put_IsEnabled(false);
    }

    bool active() const noexcept override { return enabled_; }

    void update(const MediaSessionState& state) override
    {
        const HString title{wide_title(state.title)};
        checked(updater_->ClearAll());
        checked(updater_->put_Type(smtc::PlaybackType::music));
        ComPtr<smtc::MusicProperties> music;
        checked(updater_->get_MusicProperties(music.GetAddressOf()));
        checked(music->put_Title(title.get()));
        checked(updater_->Update());

        const auto status = !state.enabled             ? smtc::PlaybackStatus::closed
            : state.playback == MediaPlayback::playing ? smtc::PlaybackStatus::playing
            : state.playback == MediaPlayback::paused  ? smtc::PlaybackStatus::paused
                                                       : smtc::PlaybackStatus::stopped;
        checked(controls_->put_PlaybackStatus(status));
        checked(controls_->put_IsEnabled(state.enabled));
        enabled_ = state.enabled;
    }

private:
    Apartment apartment_;
    ComPtr<smtc::Controls> controls_;
    ComPtr<smtc::DisplayUpdater> updater_;
    ComPtr<smtc::ButtonHandler> handler_;
    smtc::Token token_{};
    bool enabled_{};
};

} // namespace

std::unique_ptr<SystemMediaSession> make_system_media_session(std::uintptr_t window,
    std::shared_ptr<MediaCommandInbox> inbox)
{
    return std::make_unique<WindowsMediaSession>(window, std::move(inbox));
}

} // namespace wiola::app
