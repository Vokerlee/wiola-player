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
#include <wiola/audio/spectrum_analyzer.hpp>
#endif

#include <QPointF>
#include <QRectF>
#include <QWidget>

#include <array>
#include <memory>
#include <vector>

namespace wiola::gui {

/// A value-driven frequency plot. It emits authored band edits and knows no playback service,
/// filter histories, persistence keys or analysis worker. Coordinates use Hz and dB.
class EqualizerGraph final : public QWidget {
    Q_OBJECT

public:
    static constexpr double minimum_frequency{20.0};
    static constexpr double maximum_frequency{20000.0};

    explicit EqualizerGraph(QWidget* parent = nullptr);
    void set_program(audio::EqualizerProgram program,
        std::array<bool, audio::EqualizerProgram::capacity> active, float gain_limit);
    void set_response(std::vector<QPointF> points);
    void set_selected_response(std::vector<QPointF> points);
    void set_peak_hold(bool enabled);
    [[nodiscard]] std::array<QPointF, 2> width_positions() const;
    void set_spectrum(std::shared_ptr<const audio::Spectrum> before,
        std::shared_ptr<const audio::Spectrum> after);
    void select_band(audio::EqualizerBandId id);

    [[nodiscard]] audio::EqualizerBandId selected_band() const noexcept { return selected_; }

    [[nodiscard]] QRectF plot_area() const;
    [[nodiscard]] QPointF band_position(audio::EqualizerBandId id) const;
    [[nodiscard]] double frequency_at(double x) const;
    [[nodiscard]] double gain_at(double y) const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void editing_started();
    void editing_finished();
    void band_selected(qulonglong id);
    void band_edited(wiola::audio::EqualizerBand band);
    void band_added(double frequency, float gain);
    void remove_requested(qulonglong id);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    bool event(QEvent*) override;

private:
    [[nodiscard]] const audio::EqualizerBand* band(audio::EqualizerBandId id) const;
    [[nodiscard]] audio::EqualizerBandId hit(QPointF position) const;
    [[nodiscard]] QPointF point(double frequency, double db) const;
    [[nodiscard]] QPointF point(const QRectF& area, double frequency, double db) const;
    void drag(QPointF position);
    void paint_axes(QPainter& painter) const;
    void paint_response(QPainter& painter) const;
    void paint_bands(QPainter& painter) const;
    void paint_spectrum(QPainter& painter, const audio::Spectrum& spectrum, QColor color) const;

    audio::EqualizerProgram program_;
    std::array<bool, audio::EqualizerProgram::capacity> active_{};
    std::vector<QPointF> response_;
    std::vector<QPointF> selected_response_;
    std::shared_ptr<audio::Spectrum> peaks_;
    bool peak_hold_{false};
    int width_handle_{-1};
    std::shared_ptr<const audio::Spectrum> before_;
    std::shared_ptr<const audio::Spectrum> after_;
    audio::EqualizerBandId selected_{};
    float gain_limit_{audio::EqualizerConfig{}.max_band_gain_db};
    bool dragging_{false};
    QPointF drag_origin_;
    bool moved_{false};
};

} // namespace wiola::gui
