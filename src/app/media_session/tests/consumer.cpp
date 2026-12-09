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

#include <wiola/app/media_session/system_media.hpp>

#include <type_traits>

namespace {

class Session final : public wiola::app::SystemMediaSession {
public:
    bool active() const noexcept override { return state_.enabled; }

    void update(const wiola::app::MediaSessionState& state) override { state_ = state; }

private:
    wiola::app::MediaSessionState state_;
};

} // namespace

int main()
{
    static_assert(std::is_abstract_v<wiola::app::SystemMediaSession>);
    wiola::app::MediaCommandInbox inbox;
    if (!inbox.push(wiola::app::MediaCommand::next) ||
        inbox.pop() != wiola::app::MediaCommand::next)
        return 1;

    Session session;
    session.update({true, wiola::app::MediaPlayback::playing, "Independent frontend"});
    return session.active() ? 0 : 1;
}
