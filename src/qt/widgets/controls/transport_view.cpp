/**
 * @file
 * @brief A length of time, written the way a listener reads it.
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

#include "clock.hpp"
#include "seek_bar.hpp"
#include "transport_view.hpp"

#include <qt/localization/text.hpp>
#include <qt/widgets/appearance/presentation_tokens.hpp>
#include <qt/widgets/layout/view_registry.hpp>
#include <qt/widgets/shell/action_button_binding.hpp>
#include <wiola/media/local/resource.hpp>
#include <wiola/qt/paths.hpp>

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

#include <stdexcept>

namespace wiola::gui {

TransportView::TransportView(PlayerActions& actions, QWidget* parent)
    : QGroupBox{parent}
    , actions_{actions}
{
    Text::bind(*this, &QGroupBox::setTitle, [] { return Text::tr("Now playing"); });
    setProperty("appearanceRole", "transport");

    const auto tokens = PresentationTokens{}.player;

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* body = new QVBoxLayout{this};

    title_ = Text::make<QLabel>(this, [] { return Text::tr("no track"); });
    title_->setTextFormat(Qt::PlainText);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    Text::bind(*title_, &QWidget::setAccessibleName, [] { return Text::tr("Current track"); });

    auto font = title_->font();
    font.setPointSize(font.pointSize() + tokens.track_name_point_size_step);
    font.setBold(true);
    title_->setFont(font);

    seek_ = new SeekBar{this};

    elapsed_ = new QLabel{this};

    duration_ = new QLabel{this};
    Text::bind(*elapsed_, &QWidget::setAccessibleName, [] { return Text::tr("Elapsed time"); });
    Text::bind(*duration_, &QWidget::setAccessibleName, [] { return Text::tr("Total duration"); });
    duration_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    body->addWidget(title_);
    body->addWidget(seek_);

    auto* times = new QHBoxLayout;
    times->addWidget(elapsed_);
    times->addWidget(duration_);
    body->addLayout(times);

    auto* controls = new QHBoxLayout;
    body->addLayout(controls);

    for (const auto& descriptor : action_descriptors()) {
        auto* button = new QPushButton{this};
        const bool icon = descriptor.icon.has_value() && descriptor.id != PlayerAction::open;
        new ActionButtonBinding{*button, *actions_.action(descriptor.id),
            icon ? ActionButtonPresentation::icon_only : ActionButtonPresentation::text};

        if (icon)
            button->setMinimumWidth(descriptor.id == PlayerAction::play ? tokens.play_button_width
                                                                        : tokens.icon_button_width);

        if (descriptor.id == PlayerAction::equalizer) {
            Text::bind(*button, &QWidget::setAccessibleName, [] { return Text::tr("Equalizer"); });
            Text::bind(*button, &QWidget::setToolTip, [] { return Text::tr("Open equalizer"); });
        }

        button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        buttons_[static_cast<std::size_t>(descriptor.id)] = button;

        if (descriptor.id == PlayerAction::previous || descriptor.id == PlayerAction::play ||
            descriptor.id == PlayerAction::next)
            controls->addWidget(button);
        else
            button->hide();
    }

    Text::on_change(*this, [this] { present(state_); });

    connect(seek_, &SeekBar::seek_started, this, [this] { seek_origin_ = state_.playback; });
    connect(seek_, &SeekBar::seek_cancelled, this, [this] { seek_origin_.reset(); });
    connect(seek_, &SeekBar::seek_requested, this, [this](double fraction) {
        const auto origin = seek_origin_.value_or(state_.playback);
        seek_origin_.reset();
        if (origin.identity && origin.total_time)
            emit seek_requested(app::SeekRequest{*origin.identity, *origin.total_time * fraction});
    });
    connect(seek_, &SeekBar::dragged, this, &TransportView::show_time);
}

void TransportView::register_views(ViewRegistry& registry)
{
    const auto add = [&](const char* key, QWidget* widget, LayoutComponentKind kind,
                         bool structure = false) {
        if (widget->objectName().isEmpty())
            widget->setObjectName(QString::fromLatin1(key));
        if (!registry.add(component_view(key), widget, kind, structure))
            throw std::logic_error{"duplicate transport view"};
    };
    add("transportSection", this, LayoutComponentKind::group, true);
    add("trackLabel", title_, LayoutComponentKind::status);
    add("positionBar", seek_, LayoutComponentKind::transport);
    add("elapsedTime", elapsed_, LayoutComponentKind::status);
    add("totalDuration", duration_, LayoutComponentKind::status);

    for (const auto& descriptor : legacy_view_descriptors())
        if (descriptor.action)
            add(descriptor.key, buttons_[static_cast<std::size_t>(*descriptor.action)],
                LayoutComponentKind::button);
}

void TransportView::present(const app::PlayerPresentation& state)
{
    const bool changed = state.playback.selection_revision != state_.playback.selection_revision ||
        state.playback.track != state_.playback.track ||
        state.playback.track.label() != state_.playback.track.label();

    state_ = state;

    if (changed)
        seek_->set_fraction(0);

    const auto& playback = state_.playback;
    actions_.set_playing(playback.loaded && playback.playing);
    actions_.set_repeat(state.repeat);
    actions_.set_shuffled(state.shuffled);

    for (const auto action :
        {PlayerAction::play, PlayerAction::stop, PlayerAction::previous, PlayerAction::next})
        actions_.set_available(action, playback.loaded);

    seek_->setEnabled(playback.loaded && playback.seekable && playback.total_time &&
        *playback.total_time > units::Time{});

    QString title{Text::tr("no track")};

    if (playback.loaded) {
        const auto path = media::local_path(playback.track);
        title = path ? platform::qt::QtPathAdapter::to_qt(path->filename())
                     : QString::fromStdString(playback.track.label());
    }

    title_->setText(title);
    title_->setToolTip(title);
    show_time();
}

void TransportView::show_time()
{
    const auto& playback = state_.playback;

    if (!playback.loaded) {
        elapsed_->clear();
        duration_->clear();
        seek_->set_fraction(0);

        return;
    }

    const auto total = playback.total_time;
    const auto shown =
        seek_->dragging() && total ? *total * seek_->fraction() : playback.time_played;
    elapsed_->setText(as_clock(shown));
    duration_->setText(total ? as_clock(*total) : QString{"--:--"});

    if (total && *total > units::Time{})
        seek_->set_fraction(shown.get<units::Sec>() / total->get<units::Sec>());
}

} // namespace wiola::gui
