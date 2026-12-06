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
#include <wiola/app/playback/sound_tools_control.hpp>
#endif

#include <QWidget>

#include <functional>
#include <optional>

class QCheckBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QSlider;

namespace wiola::gui {

/// Additional effects use their own control/store and never author manual EQ bands.
class DjFilterControls final : public QWidget {
    Q_OBJECT
public:
    DjFilterControls(app::SoundToolsControl& control, QWidget* parent);
    void refresh();

signals:
    void changed();
    void failed(const QString& message);

private:
    void change(const std::function<void(audio::SoundToolsSettings&)>& edit);
    void run(const std::function<bool()>& command);
    app::SoundToolsControl& control_;
    QCheckBox* enabled_;
    QGroupBox* deesser_;
    QGroupBox* compression_;
    QGroupBox* rumble_;
    QSlider* deess_amount_;
    QSlider* compression_amount_;
    QSlider* deess_frequency_;
    QLabel* deess_frequency_value_;
    QDoubleSpinBox* rumble_frequency_;
    QLabel* deess_value_;
    QLabel* compression_value_;
    QLabel* deess_reading_;
    QLabel* compression_reading_;
    std::optional<audio::SoundToolsSettings> shown_;
};

} // namespace wiola::gui
