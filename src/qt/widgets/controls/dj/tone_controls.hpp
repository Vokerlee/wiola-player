/**
 * @file
 * @brief Simple tone controls and live equalizer measurements.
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

#ifndef Q_MOC_RUN
#include <wiola/app/playback/equalizer_control.hpp>
#endif

#include <QWidget>

#include <array>
#include <functional>

class QLabel;
class QSlider;

namespace wiola::gui {

/// Gentle tone controls, sharing the existing EQ program, persistence and undo history.
class DjToneControls final : public QWidget {
    Q_OBJECT
public:
    DjToneControls(app::EqualizerControl& control, QWidget* parent);
    void refresh();

protected:
    void hideEvent(QHideEvent*) override;

signals:
    void changed();
    void failed(const QString& message);

private:
    void run(const std::function<void()>& command);
    app::EqualizerControl& control_;
    std::array<QSlider*, 3> tones_;
    std::array<QLabel*, 3> tone_values_;
};

} // namespace wiola::gui
