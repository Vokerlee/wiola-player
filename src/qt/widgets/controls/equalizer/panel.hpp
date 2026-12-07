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
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#endif

#include <QElapsedTimer>
#include <QWidget>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;

namespace wiola::gui {

class EqualizerListeningTools;
class EqualizerPresetBrowser;
class EqualizerSessionTools;
class EqualizerBandEditor;
class EqualizerGraph;

/// Adapts application commands to independent graph/editor views. The control outlives this
/// window. Hidden windows unsubscribe from analysis; rendering and storage stay outside Qt.
class EqualizerPanel final : public QWidget {
    Q_OBJECT

public:
    EqualizerPanel(app::EqualizerControl& equalizer, app::PlayerControl::Handle player,
        QWidget* parent);
    ~EqualizerPanel() override;

signals:
    void dj_requested();

protected:
    bool event(QEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void end_audition();
    void synchronize();
    void rebuild_rows();
    void select_band(audio::EqualizerBandId id);
    void edit_band(audio::EqualizerBand band);
    void add_band(double frequency, float gain);
    void remove_band(audio::EqualizerBandId id);
    void apply(audio::EqualizerProgram program);
    void refresh_response();
    void refresh_status();
    void spectrum_subscription();
    void poll();

    app::EqualizerControl& equalizer_;
    app::PlayerControl::Handle player_;
    audio::EqualizerProgram program_;
    pcm::StreamSpec spec_{};
    audio::EqualizerBandId selected_{};
    std::shared_ptr<const app::SpectrumSnapshot> spectrum_;
    EqualizerListeningTools* listening_;
    EqualizerPresetBrowser* presets_;
    EqualizerSessionTools* session_tools_;
    EqualizerGraph* graph_;
    EqualizerBandEditor* editor_;
    QListWidget* bands_;
    QCheckBox* enabled_;
    QCheckBox* spectrum_enabled_;
    QCheckBox* freeze_;
    QPushButton* listen_;
    QPushButton* add_;
    QPushButton* remove_;
    QPushButton* reset_band_;
    float comparison_gain_{1};
    QLabel* preamp_;
    QLabel* status_;
    QTimer* timer_;
    QElapsedTimer spectrum_clock_;
    bool spectrum_stale_{true};
};

} // namespace wiola::gui
