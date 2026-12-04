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

#include "filter_controls.hpp"
#include "panel.hpp"
#include "tone_controls.hpp"

#include <qt/localization/text.hpp>

#include <QHideEvent>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace wiola::gui {

DjPanel::DjPanel(app::EqualizerControl& equalizer, app::SoundToolsControl& filters, QWidget* parent)
    : QWidget(parent, Qt::Window)
    , equalizer_{equalizer}
    , tones_{new DjToneControls{equalizer, this}}
    , filters_{new DjFilterControls{filters, this}}
    , pages_{new QTabWidget{this}}
    , unavailable_{new QLabel{this}}
    , timer_{new QTimer{this}}
{
    setObjectName("djPanel");
    pages_->setObjectName("djPages");
    Text::bind(*this, &QWidget::setWindowTitle, [] { return Text::tr("DJ tools"); });
    auto* layout = new QVBoxLayout{this};
    auto* description = Text::make<QLabel>(this,
        [] { return Text::tr("Shape the sound without changing your manual EQ bands."); });
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* scroll = new QScrollArea{pages_};
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(tones_);
    pages_->addTab(scroll, {});
    auto* filter_scroll = new QScrollArea{pages_};
    filter_scroll->setWidgetResizable(true);
    filter_scroll->setFrameShape(QFrame::NoFrame);
    filter_scroll->setWidget(filters_);
    pages_->addTab(filter_scroll, {});
    Text::on_change(*this, [this] {
        pages_->setTabText(0, Text::tr("Tone"));
        pages_->setTabText(1, Text::tr("Filters"));
    });
    layout->addWidget(pages_, 1);

    unavailable_->setWordWrap(true);
    Text::bind(*unavailable_, &QLabel::setText,
        [] { return Text::tr("Enable the equalizer to use the tone faders."); });
    layout->addWidget(unavailable_);
    auto* open = Text::make<QPushButton>(this, [] { return Text::tr("Open equalizer"); });
    open->setObjectName("djOpenEqualizer");
    layout->addWidget(open, 0, Qt::AlignTrailing);
    connect(open, &QPushButton::clicked, this, &DjPanel::equalizer_requested);
    auto* status = new QLabel{this};
    status->setObjectName("djStatus");
    status->setWordWrap(true);
    layout->addWidget(status);
    connect(tones_, &DjToneControls::changed, status, &QLabel::clear);
    connect(tones_, &DjToneControls::failed, status, &QLabel::setText);
    connect(filters_, &DjFilterControls::changed, status, &QLabel::clear);
    connect(filters_, &DjFilterControls::failed, status, &QLabel::setText);
    connect(timer_, &QTimer::timeout, this, &DjPanel::refresh);
    timer_->setObjectName("djRefresh");
    timer_->setInterval(100);
    refresh();
    resize(std::min(screen()->availableGeometry().width(), fontMetrics().averageCharWidth() * 76),
        std::min(screen()->availableGeometry().height(), fontMetrics().height() * 34));
}

void DjPanel::refresh()
{
    tones_->refresh();
    filters_->refresh();
    unavailable_->setVisible(!equalizer_.enabled());
}

void DjPanel::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
    timer_->start();
}

void DjPanel::hideEvent(QHideEvent* event)
{
    timer_->stop();
    QWidget::hideEvent(event);
}

} // namespace wiola::gui
