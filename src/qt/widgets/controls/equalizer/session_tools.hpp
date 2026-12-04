/**
 * @file
 * @brief Equalizer recovery, comparison and speaker controls.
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

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;

namespace wiola::gui {

/// Editing/recovery controls; the graph and numeric inspector remain independent views.
class EqualizerSessionTools final : public QWidget {
    Q_OBJECT
public:
    EqualizerSessionTools(app::EqualizerControl& control, QWidget* parent);
    void refresh();
    void refresh_history();

signals:
    void changed();
    void failed(const QString& message);

private:
    void run(const std::function<bool()>& command);

    app::EqualizerControl& control_;
    QPushButton* undo_;
    QPushButton* redo_;
    QPushButton* reset_;
    QPushButton* a_;
    QPushButton* b_;
    QPushButton* copy_;
    QCheckBox* separate_;
    QComboBox* channel_;
    QLabel* mode_;
};

} // namespace wiola::gui
