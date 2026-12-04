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

#include "session_tools.hpp"

#include <qt/localization/text.hpp>

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <exception>

namespace wiola::gui {
namespace {

QString channel_name(pcm::StreamSpec spec, std::size_t channel)
{
    switch (pcm::channel_role(spec, channel)) {
    case pcm::ChannelRole::mono:
        return Text::tr("Mono");
    case pcm::ChannelRole::front_left:
        return Text::tr("Front left");
    case pcm::ChannelRole::front_right:
        return Text::tr("Front right");
    case pcm::ChannelRole::front_center:
        return Text::tr("Front center");
    case pcm::ChannelRole::low_frequency:
        return Text::tr("Subwoofer (LFE)");
    case pcm::ChannelRole::side_left:
        return Text::tr("Side left");
    case pcm::ChannelRole::side_right:
        return Text::tr("Side right");
    case pcm::ChannelRole::back_left:
        return Text::tr("Rear left");
    case pcm::ChannelRole::back_right:
        return Text::tr("Rear right");
    default:
        return Text::tr("Channel %1").arg(channel + 1);
    }
}

} // namespace

EqualizerSessionTools::EqualizerSessionTools(app::EqualizerControl& control, QWidget* parent)
    : QWidget{
          parent
}
    , control_{control}
    , undo_{Text::make<QPushButton>(this, [] { return Text::tr("Undo"); })}
    , redo_{Text::make<QPushButton>(this, [] { return Text::tr("Redo"); })}
    , reset_{Text::make<QPushButton>(this, [] { return Text::tr("Reset EQ"); })}
    , a_{new QPushButton{QStringLiteral("A"), this}},
    b_{new QPushButton{QStringLiteral("B"), this}}, copy_{new QPushButton{this}},
    separate_{Text::make<QCheckBox>(this, [] { return Text::tr("Edit channels separately"); })},
    channel_{new QComboBox{this}}, mode_{new QLabel{this}}
{
    undo_->setObjectName("equalizerUndo");
    redo_->setObjectName("equalizerRedo");
    reset_->setObjectName("equalizerReset");
    a_->setObjectName("equalizerCompareA");
    b_->setObjectName("equalizerCompareB");
    copy_->setObjectName("equalizerCopyComparison");
    separate_->setObjectName("equalizerSeparateChannels");
    channel_->setObjectName("equalizerChannel");
    mode_->setObjectName("equalizerMode");
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    auto* actions = new QHBoxLayout;
    actions->addWidget(undo_);
    actions->addWidget(redo_);
    actions->addStretch();

    auto* compare = Text::make<QToolButton>(this, [] { return Text::tr("Compare"); });
    compare->setObjectName("equalizerComparisonSettings");
    compare->setCheckable(true);
    compare->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    compare->setArrowType(Qt::RightArrow);
    actions->addWidget(compare);
    actions->addWidget(reset_);
    layout->addLayout(actions);

    auto* comparison = new QGroupBox{this};
    Text::bind(*comparison, &QGroupBox::setTitle, [] { return Text::tr("Compare"); });
    auto* comparison_layout = new QHBoxLayout{comparison};
    auto* group = new QButtonGroup{this};
    for (auto* button : {a_, b_}) {
        button->setCheckable(true);
        group->addButton(button);
        comparison_layout->addWidget(button);
    }
    comparison_layout->addWidget(copy_);
    comparison_layout->addStretch();
    comparison->hide();
    layout->addWidget(comparison);
    connect(compare, &QToolButton::toggled, this, [comparison, compare](bool open) {
        comparison->setVisible(open);
        compare->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });

    auto* details = new QHBoxLayout;
    details->addWidget(mode_);
    details->addStretch();
    auto* advanced = Text::make<QToolButton>(this, [] { return Text::tr("Channel settings"); });
    advanced->setObjectName("equalizerChannelSettings");
    advanced->setCheckable(true);
    advanced->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advanced->setArrowType(Qt::RightArrow);
    details->addWidget(advanced);
    layout->addLayout(details);
    auto* channels = new QWidget{this};
    auto* channel_layout = new QHBoxLayout{channels};
    channel_layout->setContentsMargins(0, 0, 0, 0);
    channel_layout->addWidget(separate_);
    channel_layout->addWidget(channel_, 1);
    channels->hide();
    layout->addWidget(channels);
    connect(advanced, &QToolButton::toggled, this, [channels, advanced](bool open) {
        channels->setVisible(open);
        advanced->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    Text::bind(*reset_, &QWidget::setToolTip, [] {
        return Text::tr("Return this audio mode to flat, linked EQ. Undo restores your changes. "
                        "Other modes and saved presets are kept.");
    });
    Text::bind(*a_, &QWidget::setToolTip, [] { return Text::tr("Listen to version A"); });
    Text::bind(*b_, &QWidget::setToolTip, [] { return Text::tr("Listen to version B"); });
    Text::bind(*copy_, &QWidget::setToolTip, [] {
        return Text::tr("Copy the current sound to the other version before trying changes.");
    });
    connect(undo_, &QPushButton::clicked, this,
        [this] { run([this] { return control_.undo(); }); });
    connect(redo_, &QPushButton::clicked, this,
        [this] { run([this] { return control_.redo(); }); });
    connect(reset_, &QPushButton::clicked, this,
        [this] { run([this] { return control_.reset(); }); });
    connect(a_, &QPushButton::clicked, this,
        [this] { run([this] { return control_.select_comparison(0); }); });
    connect(b_, &QPushButton::clicked, this,
        [this] { run([this] { return control_.select_comparison(1); }); });
    connect(copy_, &QPushButton::clicked, this,
        [this] { run([this] { return control_.copy_comparison(); }); });
    connect(separate_, &QCheckBox::toggled, this,
        [this](bool on) { run([this, on] { return control_.set_independent(on); }); });
    connect(channel_, &QComboBox::activated, this, [this](int index) {
        run([this, index] {
            control_.select_channel(static_cast<std::size_t>(index));
            return true;
        });
    });
    auto* undo_key = new QShortcut{QKeySequence::Undo, parent};
    auto* redo_key = new QShortcut{QKeySequence::Redo, parent};
    connect(undo_key, &QShortcut::activated, undo_, &QPushButton::click);
    connect(redo_key, &QShortcut::activated, redo_, &QPushButton::click);
    Text::on_change(*this, [this] { refresh(); });
    refresh();
}

void EqualizerSessionTools::run(const std::function<bool()>& command)
{
    try {
        if (!command()) {
            refresh();
            emit failed(
                Text::tr("Could not apply these EQ settings. Your previous sound is kept.")
            );
            return;
        }
        refresh();
        emit changed();
    } catch (const std::exception&) {
        refresh();
        emit changed();
        emit failed(Text::tr("The sound changed but could not be saved. You can still use Undo."));
    }
}

void EqualizerSessionTools::refresh_history()
{
    undo_->setEnabled(control_.can_undo());
    redo_->setEnabled(control_.can_redo());
}

void EqualizerSessionTools::refresh()
{
    refresh_history();
    a_->setChecked(control_.comparison_slot() == 0);
    b_->setChecked(control_.comparison_slot() == 1);
    copy_->setText(control_.comparison_slot() == 0 ? Text::tr("Copy A → B")
                                                   : Text::tr("Copy B → A"));
    const auto spec = control_.stream_spec();
    QString mode;
    switch (control_.mode()) {
    case audio::EqualizerMode::mono:
        mode = Text::tr("Mono");
        break;
    case audio::EqualizerMode::stereo:
        mode = Text::tr("Stereo");
        break;
    case audio::EqualizerMode::surround:
        mode = QStringLiteral("5.1");
        break;
    default:
        mode = Text::tr("%1 channels").arg(spec.num_channels);
        break;
    }
    mode_->setText(Text::tr("%1 · %2").arg(mode,
        control_.independent() ? Text::tr("Separate channels")
                               : Text::tr("All channels together")));
    const QSignalBlocker separate_block{separate_};
    separate_->setChecked(control_.independent());
    separate_->setEnabled(spec.num_channels <= audio::EqualizerProgram::max_channels);
    const QSignalBlocker channel_block{channel_};
    channel_->clear();
    for (std::size_t channel = 0;
        channel < std::min(spec.num_channels, audio::EqualizerProgram::max_channels); ++channel)
        channel_->addItem(channel_name(spec, channel));
    channel_->setCurrentIndex(static_cast<int>(control_.channel()));
    channel_->setEnabled(control_.independent());
}

} // namespace wiola::gui
