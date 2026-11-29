/**
 * @file
 * @brief Qt text context and explicit presentation bindings.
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

#include <QCoreApplication>
#include <QObject>
#include <QPointer>

#include <functional>
#include <utility>

namespace wiola::gui {

/// Qt's ordinary translation context, with explicit lifetime-scoped presentation updates.
class Text {
    Q_DECLARE_TR_FUNCTIONS(wiola::gui::Text)

public:
    using Renderer = std::function<QString()>;

    /// Runs once now and after a completed language change. QObject owns disconnection.
    static void on_change(QObject& owner, std::function<void()> render);

    template<typename Widget, typename Parent>
    [[nodiscard]] static Widget* make(Parent* parent, Renderer produce)
    {
        auto* widget = new Widget{parent};

        if constexpr (requires(Widget& value) { value.setText(QString{}); })
            bind(*widget, &Widget::setText, std::move(produce));
        else
            bind(*widget, &Widget::setTitle, std::move(produce));

        return widget;
    }

    template<typename Receiver, typename Setter>
    static void bind(Receiver& receiver, Setter setter, Renderer produce)
    {
        on_change(receiver,
            [target = QPointer<Receiver>{&receiver}, setter, produce = std::move(produce)] {
                const auto text = produce();

                if (target)
                    std::invoke(setter, target.data(), text);
            });
    }
};

} // namespace wiola::gui
