/**
 * @file
 * @brief The window a listener shapes the sound from.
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
#include <wiola/audio/equalizer_program.hpp>
#endif

#include <QWidget>

#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;

namespace wiola::gui {

/// Precise, keyboard-accessible editing of one owned band value. No service/storage dependency.
class EqualizerBandEditor final : public QWidget {
    Q_OBJECT

public:
    explicit EqualizerBandEditor(QWidget* parent = nullptr);
    void set_band(std::optional<audio::EqualizerBand> band, float gain_limit, bool active,
        double maximum_frequency);
    [[nodiscard]] static QString filter_name(audio::FilterKind kind);

signals:
    void band_edited(wiola::audio::EqualizerBand band);

private:
    enum class Field {
        kind,
        frequency,
        gain,
        quality,
        enabled,
    };
    void edited(Field field);
    void translate_types();
    std::optional<audio::EqualizerBand> band_;
    QComboBox* kind_;
    QDoubleSpinBox* frequency_;
    QDoubleSpinBox* gain_;
    QDoubleSpinBox* quality_;
    QCheckBox* enabled_;
    QLabel* notice_;
};

} // namespace wiola::gui
