/**
 * @file
 * @brief Named equalizer preset selection and management.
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

#include <string>

class QComboBox;
class QDialog;
class QLineEdit;
class QPushButton;

namespace wiola::gui {

/// A short preset picker; naming and library management are disclosed on request.
class EqualizerPresetBrowser final : public QWidget {
    Q_OBJECT
public:
    EqualizerPresetBrowser(app::EqualizerControl& control, QWidget* parent);
    void refresh();

signals:
    void changed();
    void message(const QString& text);

protected:
    void hideEvent(QHideEvent*) override;

private:
    void load(int index);
    void save();
    void rename();
    void remove();
    void import_file();
    void export_file();
    [[nodiscard]] std::string selected_name() const;
    void report(bool accepted);

    app::EqualizerControl& control_;
    QDialog* details_;
    QComboBox* presets_;
    QLineEdit* name_;
    QPushButton* rename_;
    QPushButton* remove_;
};

} // namespace wiola::gui
