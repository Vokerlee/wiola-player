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

#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace wiola::gui {

DjPanel::DjPanel(app::EqualizerControl& equalizer, app::SoundToolsControl& filters, QWidget* parent)
    : QWidget(parent, Qt::Window)
    , equalizer_{equalizer}
    , tones_{new DjToneControls{equalizer, this}}
    , filters_{new DjFilterControls{filters, this}}
    , unavailable_{new QLabel{this}}
    , timer_{new QTimer{this}}
{
    setObjectName("djPanel");
    Text::bind(*this, &QWidget::setWindowTitle, [] { return Text::tr("DJ tools"); });
    auto* layout = new QVBoxLayout{this};
    const auto spacing = fontMetrics().height();
    layout->setContentsMargins(spacing, spacing, spacing, spacing);
    layout->setSpacing(spacing);
    auto* description = Text::make<QLabel>(this,
        [] { return Text::tr("Shape the sound without changing your manual EQ bands."); });
    description->setWordWrap(true);
    description->setProperty("appearanceRole", "supporting");
    layout->addWidget(description);

    auto* scroll = new QScrollArea{this};
    scroll->setObjectName("djWindowScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget{scroll};
    auto* content_layout = new QVBoxLayout{content};
    content_layout->setSizeConstraint(QLayout::SetMinimumSize);
    content_layout->setContentsMargins(0, 0, 0, 0);
    content_layout->setAlignment(Qt::AlignTop);
    auto* workspace = new QWidget{content};
    workspace->setObjectName("djWorkspace");
    auto* columns = new QHBoxLayout{workspace};
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(spacing);
    columns->addWidget(tones_, 2);
    columns->addWidget(filters_, 3);
    content_layout->addWidget(workspace);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    unavailable_->setWordWrap(true);
    Text::bind(*unavailable_, &QLabel::setText,
        [] { return Text::tr("Enable the equalizer to use the tone faders."); });
    auto* footer = new QHBoxLayout;
    footer->addWidget(unavailable_, 1);
    footer->addStretch();
    auto* open = Text::make<QPushButton>(this, [] { return Text::tr("Open equalizer"); });
    open->setObjectName("djOpenEqualizer");
    footer->addWidget(open);
    layout->addLayout(footer);
    connect(open, &QPushButton::clicked, this, &DjPanel::equalizer_requested);
    auto* status = new QLabel{this};
    status->setObjectName("djStatus");
    status->setWordWrap(true);
    status->setProperty("status", "error");
    status->hide();
    layout->addWidget(status);
    const auto clear = [status] {
        status->clear();
        status->hide();
    };
    const auto failure = [status](const QString& message) {
        status->setText(message);
        status->show();
    };
    connect(tones_, &DjToneControls::changed, status, clear);
    connect(tones_, &DjToneControls::failed, status, failure);
    connect(filters_, &DjFilterControls::changed, status, clear);
    connect(filters_, &DjFilterControls::failed, status, failure);
    connect(timer_, &QTimer::timeout, this, &DjPanel::refresh);
    timer_->setObjectName("djRefresh");
    timer_->setInterval(100);
    refresh();
    const auto width =
        std::min(screen()->availableGeometry().width(), fontMetrics().averageCharWidth() * 150);
    const auto content_width =
        width - layout->contentsMargins().left() - layout->contentsMargins().right();
    const auto content_height =
        std::max(content->sizeHint().height(), content->heightForWidth(content_width));
    const auto chrome = sizeHint().height() - scroll->sizeHint().height();
    resize(width, std::min(screen()->availableGeometry().height(), content_height + chrome));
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
