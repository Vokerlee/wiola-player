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

#include <QWidget>

class QLabel;
class QTabWidget;
class QTimer;

namespace wiola::app {

class EqualizerControl;
class SoundToolsControl;

} // namespace wiola::app

namespace wiola::gui {

class DjToneControls;
class DjFilterControls;

/// A separate listening-tools window; opening/closing it never changes the sound.
class DjPanel final : public QWidget {
    Q_OBJECT
public:
    DjPanel(app::EqualizerControl& equalizer, app::SoundToolsControl& filters, QWidget* parent);

signals:
    void equalizer_requested();

protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void refresh();
    app::EqualizerControl& equalizer_;
    DjToneControls* tones_;
    DjFilterControls* filters_;
    QTabWidget* pages_;
    QLabel* unavailable_;
    QTimer* timer_;
};

} // namespace wiola::gui
