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
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#endif

#include <QWidget>

#include <cstddef>
#include <string>

class QComboBox;
class QDialog;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace wiola::gui {

/// A short preset picker; naming and library management are disclosed on request.
class EqualizerPresetBrowser final : public QWidget {
    Q_OBJECT
public:
    EqualizerPresetBrowser(app::EqualizerControl& control, app::PlayerControl::Handle player,
        QWidget* parent);
    void refresh();
    void poll();

signals:
    void changed();
    void message(const QString& text);

protected:
    void hideEvent(QHideEvent*) override;

private:
    void load(int index);
    void restore_selection();
    void save();
    void rename();
    void remove();
    void refresh_library();
    void refresh_management_actions();
    [[nodiscard]] app::EqualizerPresetId managed_id() const;
    bool select_managed(const app::EqualizerPresetId& id);
    [[nodiscard]] std::string managed_name() const;
    bool select_managed(const std::string& name);
    void move_selected(int offset);
    [[nodiscard]] bool reorder(const app::EqualizerPresetId& id, std::size_t position);
    void show_context_menu(const QPoint& position);
    void import_file();
    void export_file();
    [[nodiscard]] std::string selected_name() const;
    void report(bool accepted);

    app::EqualizerControl& control_;
    app::PlayerControl::Handle player_;
    std::optional<app::PresetState> observed_{};
    QDialog* details_;
    QComboBox* presets_;
    QLineEdit* name_;
    QListWidget* saved_;
    QPushButton* move_up_;
    QPushButton* move_down_;
    QPushButton* rename_;
    QPushButton* remove_;
};

} // namespace wiola::gui
