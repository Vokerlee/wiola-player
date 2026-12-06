/**
 * @file
 * @brief A centered decibel scale with native slider interaction.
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

#include "decibel_fader.hpp"

#include <QLocale>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionSlider>

#include <algorithm>
#include <array>

namespace wiola::gui {

DecibelFader::DecibelFader(QWidget* parent)
    : QSlider{Qt::Vertical, parent}
{
    setProperty("appearanceRole", "toneFader");
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setSingleStep(1);
    setPageStep(steps_per_db);
}

QSize DecibelFader::sizeHint() const
{
    const auto line = fontMetrics().height();
    return {line * 6, line * 13};
}

QSize DecibelFader::minimumSizeHint() const
{
    return sizeHint();
}

void DecibelFader::paintEvent(QPaintEvent*)
{
    QStyleOptionSlider option;
    initStyleOption(&option);

    // Use the native style's handle geometry for both drawing and hit testing.
    const auto handle_at = [&](int position) {
        option.sliderPosition = position;
        option.sliderValue = position;
        return style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, this);
    };
    const auto neutral = std::clamp(0, minimum(), maximum());
    const auto zero = handle_at(neutral).center();
    const auto bottom = handle_at(minimum()).center();
    const auto top = handle_at(maximum()).center();
    const auto handle = handle_at(sliderPosition());
    const auto group = isEnabled() ? QPalette::Active : QPalette::Disabled;
    const auto color = [&](QPalette::ColorRole role) {
        return palette().color(group, role);
    };

    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{color(QPalette::Mid), 4, Qt::SolidLine, Qt::RoundCap});
    painter.drawLine(top, bottom);

    // Gain is bipolar: an untouched fader has no colored boost/cut segment.
    painter.setPen(QPen{color(QPalette::Highlight), 4, Qt::SolidLine, Qt::RoundCap});
    painter.drawLine(zero, handle.center());

    const auto unit = fontMetrics().height();
    const std::array ticks{minimum(), minimum() / 2, neutral, maximum() / 2, maximum()};
    for (const auto tick : ticks) {
        const auto center = handle_at(tick).center();
        const auto is_zero = tick == neutral;
        painter.setPen(QPen{color(is_zero ? QPalette::Text : QPalette::PlaceholderText),
            is_zero ? 2.0 : 1.0});
        const auto length = is_zero ? unit / 2 : unit / 3;
        painter.drawLine(center.x() - length, center.y(), center.x() + length, center.y());

        auto text = locale().toString(tick / steps_per_db);
        if (tick > 0)
            text.prepend('+');

        painter.drawText(QRect{0, center.y() - unit / 2, center.x() - unit, unit},
            Qt::AlignTrailing | Qt::AlignVCenter, text);
    }

    painter.setBrush(color(QPalette::Button));
    painter.setPen(QPen{color(hasFocus() ? QPalette::Highlight : QPalette::Mid),
        hasFocus() ? 2.0 : 1.0});
    painter.drawRoundedRect(QRectF{handle}.adjusted(1, 1, -1, -1), 4, 4);

    painter.setPen(QPen{color(QPalette::ButtonText), 2, Qt::SolidLine, Qt::RoundCap});
    const auto grip = handle.adjusted(handle.width() / 4, 0, -handle.width() / 4, 0);
    painter.drawLine(grip.left(), grip.center().y(), grip.right(), grip.center().y());
}

} // namespace wiola::gui
