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

#include <QElapsedTimer>
#include <QWidget>

#include <array>
#include <cstdint>
#include <functional>

class QCheckBox;
class QLabel;
class QProgressBar;
class QSlider;

namespace wiola::gui {

/// Gentle tone editing and audio readings, independent of the advanced band editor.
class EqualizerListeningTools final : public QWidget {
    Q_OBJECT
public:
    EqualizerListeningTools(app::EqualizerControl& control, QWidget* parent);
    void refresh();
    void poll();

signals:
    void changed();
    void failed(const QString& message);

private:
    void run(const std::function<void()>& command);
    app::EqualizerControl& control_;
    std::array<QSlider*, 3> tones_;
    std::array<QLabel*, 3> tone_values_;
    std::array<QProgressBar*, 2> meters_;
    std::array<QLabel*, 2> levels_;
    std::array<std::uint64_t, 2> sequences_{};
    std::array<std::uint64_t, 2> epochs_{};
    std::array<std::uint64_t, 2> clip_baselines_{};
    std::array<QElapsedTimer, 2> clocks_;
    QCheckBox* preserve_;
    QCheckBox* match_;
    QLabel* comparison_;
    QLabel* protection_;
};

} // namespace wiola::gui
