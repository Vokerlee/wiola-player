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

#include "response_graph.hpp"

#include <qt/localization/text.hpp>

#include <QEvent>
#include <QKeyEvent>
#include <QLineF>
#include <QLinearGradient>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace wiola::gui {

EqualizerGraph::EqualizerGraph(QWidget* parent)
    : QWidget{parent}
{
    setObjectName("equalizerGraph");
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    Text::bind(*this, &QWidget::setAccessibleName,
        [] { return Text::tr("Equalizer response graph"); });
    Text::bind(*this, &QWidget::setToolTip, [] {
        return Text::tr("Drag a point to change frequency and gain. Use the wheel for width. "
                        "Double-click to add a band.");
    });
    Text::on_change(*this, [this] { update(); });
}

QSize EqualizerGraph::sizeHint() const
{
    return {fontMetrics().averageCharWidth() * 84, fontMetrics().height() * 18};
}

QSize EqualizerGraph::minimumSizeHint() const
{
    return {fontMetrics().averageCharWidth() * 34, fontMetrics().height() * 12};
}

void EqualizerGraph::set_program(audio::EqualizerProgram program,
    std::array<bool, audio::EqualizerProgram::capacity> active, float gain_limit)
{
    program.count = std::min(program.count, audio::EqualizerProgram::capacity);
    program_ = std::move(program);
    active_ = active;
    gain_limit_ = gain_limit;

    if (!band(selected_)) {
        selected_ = {};
        const bool finished = std::exchange(dragging_, false);
        if (finished)
            emit editing_finished();
    }

    update();
}

void EqualizerGraph::set_response(std::vector<QPointF> points)
{
    response_ = std::move(points);
    update();
}

void EqualizerGraph::set_selected_response(std::vector<QPointF> points)
{
    selected_response_ = std::move(points);
    update();
}

void EqualizerGraph::set_peak_hold(bool enabled)
{
    peak_hold_ = enabled;
    peaks_.reset();
    update();
}

std::array<QPointF, 2> EqualizerGraph::width_positions() const
{
    const auto* selected = band(selected_);
    if (!selected ||
        (selected->kind != audio::FilterKind::bell && selected->kind != audio::FilterKind::notch))
        return {};
    const auto edges = selected->width_edges();
    const auto area = plot_area();
    const auto position =
        point(area, selected->frequency.hz(), selected->uses_gain() ? selected->gain_db : 0.0);
    const double y =
        std::clamp(position.y() + fontMetrics().height() * 1.5, area.top() + 8, area.bottom() - 8);
    return {
        QPointF{point(area, edges[0].hz(), 0).x(), y},
        QPointF{point(area, edges[1].hz(), 0).x(), y}
    };
}

void EqualizerGraph::set_spectrum(std::shared_ptr<const audio::Spectrum> before,
    std::shared_ptr<const audio::Spectrum> after)
{
    if (!before || !after || !after_ || after->spec != after_->spec)
        peaks_.reset();
    if (peak_hold_ && after) {
        if (!peaks_ || peaks_->bins.size() != after->bins.size())
            peaks_ = std::make_shared<audio::Spectrum>(*after);
        else
            for (std::size_t i = 0; i < after->bins.size(); ++i)
                peaks_->bins[i].power = std::max(peaks_->bins[i].power, after->bins[i].power);
    }
    before_ = std::move(before);
    after_ = std::move(after);
    update();
}

void EqualizerGraph::select_band(audio::EqualizerBandId id)
{
    selected_ = band(id) ? id : audio::EqualizerBandId{};
    update();
}

const audio::EqualizerBand* EqualizerGraph::band(audio::EqualizerBandId id) const
{
    const auto found = std::ranges::find(program_.view(), id, &audio::EqualizerBand::id);
    return found == program_.view().end() ? nullptr : &*found;
}

QRectF EqualizerGraph::plot_area() const
{
    const auto metrics = fontMetrics();
    const double side = std::max(44, metrics.horizontalAdvance("-120") + 14);
    const double top = metrics.height() * 1.6;
    const double bottom = metrics.height() * 1.8;
    return {side, top, std::max(1.0, width() - 2.0 * side), std::max(1.0, height() - top - bottom)};
}

QPointF EqualizerGraph::point(double frequency, double db) const
{
    return point(plot_area(), frequency, db);
}

QPointF EqualizerGraph::point(const QRectF& area, double frequency, double db) const
{
    const double fraction =
        std::log(std::clamp(frequency, minimum_frequency, maximum_frequency) / minimum_frequency) /
        std::log(maximum_frequency / minimum_frequency);
    const double range = std::max(12.0, static_cast<double>(gain_limit_) * 1.5);
    return {area.left() + fraction * area.width(),
        area.center().y() - db / range * area.height() / 2.0};
}

double EqualizerGraph::frequency_at(double x) const
{
    const auto area = plot_area();
    const double fraction = std::clamp((x - area.left()) / area.width(), 0.0, 1.0);
    return minimum_frequency * std::pow(maximum_frequency / minimum_frequency, fraction);
}

double EqualizerGraph::gain_at(double y) const
{
    const auto area = plot_area();
    const double range = std::max(12.0, static_cast<double>(gain_limit_) * 1.5);
    return std::clamp((area.center().y() - y) / (area.height() / 2.0) * range,
        -static_cast<double>(gain_limit_), static_cast<double>(gain_limit_));
}

QPointF EqualizerGraph::band_position(audio::EqualizerBandId id) const
{
    const auto* selected = band(id);
    return selected
        ? point(selected->frequency.hz(), selected->uses_gain() ? selected->gain_db : 0.0)
        : QPointF{};
}

audio::EqualizerBandId EqualizerGraph::hit(QPointF position) const
{
    const double radius = std::max(10.0, fontMetrics().height() * 0.55);
    const auto area = plot_area();
    const auto nearby = [&](const audio::EqualizerBand& value) {
        const auto distance =
            point(area, value.frequency.hz(), value.uses_gain() ? value.gain_db : 0.0) - position;
        return distance.x() * distance.x() + distance.y() * distance.y() <= radius * radius;
    };

    if (const auto* selected = band(selected_); selected && nearby(*selected))
        return selected_;

    for (const auto& candidate : program_.view()) {
        if (nearby(candidate))
            return candidate.id;
    }
    return {};
}

void EqualizerGraph::paint_spectrum(QPainter& painter, const audio::Spectrum& spectrum,
    QColor color) const
{
    const auto area = plot_area();
    QPainterPath path;
    bool started{false};

    for (const auto& bin : spectrum.bins) {
        if (bin.frequency.hz() < minimum_frequency || bin.frequency.hz() > maximum_frequency)
            continue;

        const double x = point(area, bin.frequency.hz(), 0.0).x();
        const double y =
            area.bottom() - std::clamp((bin.dbfs() + 120.0) / 120.0, 0.0, 1.0) * area.height();
        if (!started) {
            path.moveTo(x, area.bottom());
            started = true;
        }
        path.lineTo(x, y);
    }

    if (!started)
        return;

    path.lineTo(path.currentPosition().x(), area.bottom());
    path.closeSubpath();
    auto translucent = color;
    translucent.setAlpha(45);
    QLinearGradient gradient{area.topLeft(), area.bottomLeft()};
    gradient.setColorAt(0.0, translucent);
    translucent.setAlpha(8);
    gradient.setColorAt(1.0, translucent);
    painter.fillPath(path, gradient);
    color.setAlpha(150);
    painter.setPen(QPen{color, 1.0});
    painter.drawPath(path);
}

void EqualizerGraph::paint_axes(QPainter& painter) const
{
    const auto area = plot_area();
    const double line_height = fontMetrics().height();
    QColor grid = palette().color(QPalette::Mid);
    grid.setAlpha(70);
    painter.setPen(grid);
    painter.drawRect(area);

    double last_label_end = -std::numeric_limits<double>::infinity();
    for (const double frequency :
        {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
        const auto x = point(area, frequency, 0.0).x();
        painter.setPen(grid);
        painter.drawLine(QPointF{x, area.top()}, QPointF{x, area.bottom()});
        const auto label = frequency >= 1000.0 ? locale().toString(frequency / 1000.0, 'g', 2) + "k"
                                               : locale().toString(frequency, 'f', 0);
        painter.setPen(palette().color(QPalette::Text));
        const double label_width =
            fontMetrics().horizontalAdvance(label) + fontMetrics().averageCharWidth();
        const QRectF label_area{x - label_width / 2.0, area.bottom() + 4, label_width, line_height};
        if (label_area.left() >= last_label_end) {
            painter.drawText(label_area, Qt::AlignCenter, label);
            last_label_end = label_area.right();
        }
    }

    const double range = std::max(12.0, static_cast<double>(gain_limit_) * 1.5);
    for (int index = -3; index <= 3; ++index) {
        const double gain = index * range / 3.0;
        const auto y = point(area, minimum_frequency, gain).y();
        painter.setPen(grid);
        painter.drawLine(QPointF{area.left(), y}, QPointF{area.right(), y});
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(QRectF{0, y - line_height / 2.0, area.left() - 7, line_height},
            Qt::AlignRight | Qt::AlignVCenter, locale().toString(gain, 'g', 3));
        if (before_ || after_)
            painter.drawText(QRectF{area.right() + 7, y - line_height / 2.0,
                                 width() - area.right() - 7, line_height},
                Qt::AlignLeft | Qt::AlignVCenter, locale().toString(-60.0 + index * 20.0, 'g', 3));
    }

    painter.setPen(palette().color(QPalette::Text));
    const auto title = fontMetrics().elidedText(Text::tr("EQ response (dB)"), Qt::ElideRight,
        static_cast<int>(area.width() / 2.0));
    painter.drawText(QRectF{area.left(), 0, area.width() / 2.0, area.top()},
        Qt::AlignLeft | Qt::AlignVCenter, title);
    if (before_ || after_)
        painter.drawText(QRectF{area.center().x(), 0, area.width() / 2.0, area.top()},
            Qt::AlignRight | Qt::AlignVCenter,
            fontMetrics().elidedText(Text::tr("Spectrum (dBFS)"), Qt::ElideRight,
                static_cast<int>(area.width() / 2.0)));
}

void EqualizerGraph::paint_response(QPainter& painter) const
{
    const auto area = plot_area();
    const auto draw = [&](const std::vector<QPointF>& points, QPen pen) {
        QPainterPath response;
        bool started{false};
        for (const auto& sample : points) {
            if (!std::isfinite(sample.y())) {
                started = false;
                continue;
            }
            const auto location = point(area, sample.x(), sample.y());
            if (started)
                response.lineTo(location);
            else
                response.moveTo(location);
            started = true;
        }
        painter.setPen(pen);
        painter.drawPath(response);
    };
    auto selected = palette().color(QPalette::Text);
    selected.setAlpha(150);
    draw(selected_response_, QPen{selected, 1.5, Qt::DashLine});
    draw(response_, QPen{palette().color(QPalette::Highlight), 2.5});
}

void EqualizerGraph::paint_bands(QPainter& painter) const
{
    const auto area = plot_area();
    const auto draw_band = [&](std::size_t index) {
        const auto& value = program_.bands[index];
        const auto location =
            point(area, value.frequency.hz(), value.uses_gain() ? value.gain_db : 0.0);
        const bool selected = value.id == selected_;
        const double radius = selected ? 9.0 : 7.0;
        const auto color = active_[index] && program_.enabled ? palette().color(QPalette::Highlight)
                                                              : palette().color(QPalette::Mid);
        painter.setPen(QPen{selected ? palette().color(QPalette::Text) : color,
            selected ? 2.0 : 1.0});
        painter.setBrush(selected ? QBrush{color} : palette().brush(QPalette::Base));
        painter.drawEllipse(location, radius, radius);
    };
    for (std::size_t index = 0; index < program_.count; ++index)
        draw_band(index);
    for (std::size_t index = 0; index < program_.count; ++index) {
        if (program_.bands[index].id == selected_)
            draw_band(index);
    }
}

void EqualizerGraph::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setLayoutDirection(Qt::LeftToRight);
    painter.fillRect(rect(), palette().brush(QPalette::Base));
    paint_axes(painter);
    painter.save();
    painter.setClipRect(plot_area().adjusted(-1, -1, 1, 1));
    if (before_)
        paint_spectrum(painter, *before_, palette().color(QPalette::Text));
    if (peaks_)
        paint_spectrum(painter, *peaks_, palette().color(QPalette::Mid));
    if (after_)
        paint_spectrum(painter, *after_, palette().color(QPalette::Highlight));
    paint_response(painter);
    painter.restore();
    paint_bands(painter);
    const auto handles = width_positions();
    if (handles[0] != QPointF{}) {
        painter.setPen(QPen{palette().color(QPalette::Text), 1, Qt::DashLine});
        painter.drawLine(handles[0], handles[1]);
        painter.setBrush(palette().brush(QPalette::Base));
        for (auto handle : handles)
            painter.drawRect(QRectF{handle.x() - 4, handle.y() - 5, 8, 10});
    }

    if (hasFocus()) {
        painter.setPen(QPen{palette().color(QPalette::Highlight), 1.0, Qt::DashLine});
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(2, 2, -3, -3));
    }
}

void EqualizerGraph::drag(QPointF position)
{
    if (const auto* current = band(selected_)) {
        auto changed = *current;
        if (width_handle_ >= 0) {
            changed.quality = changed.quality_at(units::Frequency{frequency_at(position.x())});
            emit band_edited(changed);
            return;
        }
        changed.frequency = units::Frequency{frequency_at(position.x())};
        if (changed.uses_gain())
            changed.gain_db = static_cast<float>(gain_at(position.y()));
        emit band_edited(changed);
    }
}

void EqualizerGraph::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return QWidget::mousePressEvent(event);
    width_handle_ = -1;
    const auto handles = width_positions();
    for (std::size_t i = 0; i < handles.size(); ++i) {
        if (handles[i] != QPointF{} && QLineF{handles[i], event->position()}.length() <= 10)
            width_handle_ = static_cast<int>(i);
    }
    const auto chosen = width_handle_ >= 0 ? selected_ : hit(event->position());
    if (chosen.value) {
        selected_ = chosen;
        dragging_ = true;
        drag_origin_ = event->position();
        moved_ = false;
        setFocus(Qt::MouseFocusReason);
        emit band_selected(chosen.value);
        emit editing_started();
        update();
    }
}

void EqualizerGraph::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_) {
        moved_ = moved_ || event->position() != drag_origin_;
        if (moved_)
            drag(event->position());
    } else
        QWidget::mouseMoveEvent(event);
}

void EqualizerGraph::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && dragging_) {
        if (moved_ || event->position() != drag_origin_)
            drag(event->position());
        dragging_ = false;
        emit editing_finished();
    } else
        QWidget::mouseReleaseEvent(event);
}

void EqualizerGraph::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && plot_area().contains(event->position()) &&
        !hit(event->position()).value)
        emit band_added(frequency_at(event->position().x()),
            static_cast<float>(gain_at(event->position().y())));
    else
        QWidget::mouseDoubleClickEvent(event);
}

void EqualizerGraph::wheelEvent(QWheelEvent* event)
{
    if (const auto* current = band(selected_)) {
        auto changed = *current;
        changed.quality =
            std::clamp(changed.quality * std::pow(2.0, event->angleDelta().y() / 720.0),
                audio::EqualizerProgram::minimum_quality, audio::EqualizerProgram::maximum_quality);
        emit band_edited(changed);
        event->accept();
    } else
        QWidget::wheelEvent(event);
}

void EqualizerGraph::keyPressEvent(QKeyEvent* event)
{
    const auto* current = band(selected_);
    if (!current)
        return QWidget::keyPressEvent(event);
    if (event->key() == Qt::Key_Delete) {
        emit remove_requested(current->id.value);
        return;
    }

    auto changed = *current;
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Right:
        changed.frequency = units::Frequency{std::clamp(current->frequency.hz() *
                std::pow(2.0, event->key() == Qt::Key_Right ? 1.0 / 24.0 : -1.0 / 24.0),
            minimum_frequency, maximum_frequency)};
        break;
    case Qt::Key_Up:
    case Qt::Key_Down:
        if (changed.uses_gain())
            changed.gain_db =
                std::clamp(changed.gain_db + (event->key() == Qt::Key_Up ? 0.5F : -0.5F),
                    -gain_limit_, gain_limit_);
        else
            changed.quality = std::clamp(changed.quality *
                    (event->key() == Qt::Key_Up ? 1.1 : 1.0 / 1.1),
                audio::EqualizerProgram::minimum_quality, audio::EqualizerProgram::maximum_quality);
        break;
    default:
        return QWidget::keyPressEvent(event);
    }
    emit band_edited(changed);
}

bool EqualizerGraph::event(QEvent* event)
{
    if (event->type() == QEvent::UngrabMouse || event->type() == QEvent::Hide ||
        event->type() == QEvent::FocusOut) {
        if (std::exchange(dragging_, false))
            emit editing_finished();
    }
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        updateGeometry();
    return QWidget::event(event);
}

} // namespace wiola::gui
