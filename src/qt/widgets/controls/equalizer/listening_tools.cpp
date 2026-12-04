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

#include "listening_tools.hpp"

#include <qt/localization/text.hpp>

#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>

namespace wiola::gui {

EqualizerListeningTools::EqualizerListeningTools(app::EqualizerControl& control, QWidget* parent)
    : QWidget{parent}
    , control_{control}
    , preserve_{Text::make<QCheckBox>(this, [] { return Text::tr("Keep volume"); })}
    , match_{Text::make<QCheckBox>(this, [] { return Text::tr("Match A/B volume"); })}
    , comparison_{new QLabel{this}}
    , protection_{new QLabel{this}}
{
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    auto* details = Text::make<QToolButton>(this, [] { return Text::tr("Levels and volume"); });
    details->setObjectName("equalizerLevelSettings");
    details->setCheckable(true);
    details->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    details->setArrowType(Qt::RightArrow);
    layout->addWidget(details, 0, Qt::AlignLeading);

    auto* level_group = new QGroupBox{this};
    Text::bind(*level_group, &QGroupBox::setTitle, [] { return Text::tr("Levels and volume"); });
    level_group->setObjectName("equalizerLevelDetails");
    auto* level_layout = new QVBoxLayout{level_group};
    auto* options = new QVBoxLayout;
    preserve_->setObjectName("equalizerKeepVolume");
    match_->setObjectName("equalizerMatchVolume");
    comparison_->setObjectName("equalizerMatchStatus");
    protection_->setObjectName("equalizerProtection");
    comparison_->setWordWrap(true);
    Text::bind(*preserve_, &QWidget::setToolTip, [] {
        return Text::tr("Keep quiet frequencies at their existing level. Reduce volume only when "
                        "EQ would overload. Off: reserve fixed headroom for all possible boosts.");
    });
    Text::bind(*match_, &QWidget::setToolTip, [] {
        return Text::tr("Compare tone at similar loudness. After three seconds of audio, lower the "
                        "louder version. This never raises volume.");
    });
    options->addWidget(preserve_);
    options->addWidget(match_);
    options->addWidget(comparison_);
    level_layout->addLayout(options);
    for (auto* check : {preserve_, match_})
        connect(check, &QCheckBox::toggled, this, [this] {
            run([this] {
                if (!control_.set_options(preserve_->isChecked(), match_->isChecked()))
                    emit failed(Text::tr("Could not apply these filter settings."));
            });
        });

    auto* metering = new QGridLayout;
    for (std::size_t index = 0; index < 2; ++index) {
        auto* label = Text::make<QLabel>(this,
            [index] { return index == 0 ? Text::tr("Input") : Text::tr("Output"); });
        auto* meter = new QProgressBar{this};
        meter->setObjectName(index == 0 ? "equalizerInputMeter" : "equalizerOutputMeter");
        meter->setRange(-600, 0);
        meter->setValue(-600);
        meter->setTextVisible(false);
        meter->setMaximumHeight(std::max(6, fontMetrics().height() / 2));
        Text::bind(*meter, &QWidget::setAccessibleName, [label] { return label->text(); });
        meters_[index] = meter;
        levels_[index] = new QLabel{this};
        levels_[index]->setObjectName(index == 0 ? "equalizerInputLevel" : "equalizerOutputLevel");
        levels_[index]->setWordWrap(true);

        const auto row = static_cast<int>(index) * 2;
        metering->addWidget(label, row, 0);
        metering->addWidget(levels_[index], row, 1, Qt::AlignTrailing);
        metering->addWidget(meter, row + 1, 0, 1, 2);
    }

    auto* clear = Text::make<QPushButton>(this, [] { return Text::tr("Clear clipping warnings"); });
    clear->setObjectName("equalizerClearPeaks");
    Text::bind(*clear, &QWidget::setToolTip, [] {
        return Text::tr("Dismiss recorded warnings that the signal exceeded the maximum audio "
                        "level. This does not change the sound or prevent distortion.");
    });
    metering->setColumnStretch(1, 1);
    protection_->setWordWrap(true);
    level_layout->addLayout(metering);
    level_layout->addWidget(protection_);
    level_layout->addWidget(clear, 0, Qt::AlignTrailing);
    level_group->hide();
    layout->addWidget(level_group);
    connect(details, &QToolButton::toggled, this, [level_group, details](bool open) {
        level_group->setVisible(open);
        details->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });

    connect(clear, &QPushButton::clicked, this, [this] {
        const auto readings = control_.readings();
        clip_baselines_ = {readings.input.overloads, readings.output.overloads};
        poll();
    });
    Text::on_change(*this, [this] {
        refresh();
        poll();
    });
    refresh();
}

void EqualizerListeningTools::run(const std::function<void()>& command)
{
    try {
        command();
        refresh();
        emit changed();
    } catch (const std::exception&) {
        refresh();
        emit changed();
        emit failed(Text::tr("The sound changed but could not be saved. You can still use Undo."));
    }
}

void EqualizerListeningTools::refresh()
{
    const QSignalBlocker preserve{preserve_}, match{match_};
    preserve_->setChecked(control_.workspace().preserve_volume);
    match_->setChecked(control_.workspace().match_loudness);
}

void EqualizerListeningTools::poll()
{
    const auto reading = control_.readings();
    const std::array levels{reading.input, reading.output};
    for (std::size_t index = 0; index < 2; ++index) {
        const auto& level = levels[index];
        if (level.epoch != epochs_[index]) {
            epochs_[index] = level.epoch;
            clip_baselines_[index] = 0;
            sequences_[index] = 0;
            clocks_[index].invalidate();
        }
        if (level.sequence != sequences_[index]) {
            sequences_[index] = level.sequence;
            clocks_[index].restart();
        }
        const bool fresh = clocks_[index].isValid() && clocks_[index].elapsed() < 500;
        const double peak = fresh ? audio::LevelSnapshot::dbfs(level.peak)
                                  : -std::numeric_limits<double>::infinity();
        meters_[index]->setValue(static_cast<int>(10 * std::clamp(peak, -60., 0.)));
        const bool clipping = level.overloads > clip_baselines_[index];
        levels_[index]->setText(fresh
                ? Text::tr("Peak %1 · RMS %2 dBFS%3")
                      .arg(locale().toString(audio::LevelSnapshot::dbfs(level.held_peak), 'f', 1),
                          locale().toString(audio::LevelSnapshot::dbfs(level.rms), 'f', 1),
                          clipping ? Text::tr(" · Overload") : QString{})
                : Text::tr("No audio") + (clipping ? Text::tr(" · Overload") : QString{}));
        levels_[index]->setAccessibleName(levels_[index]->text());
    }
    protection_->setText(Text::tr("Peak protection: %1 dB reduction")
            .arg(locale().toString(reading.reduction_db, 'f', 1)));
    const auto& comparison = control_.workspace().modes[static_cast<std::size_t>(control_.mode())];
    QString status;

    if (match_->isChecked()) {
        if (*comparison.versions[0] == *comparison.versions[1])
            status = Text::tr("A/B are identical");
        else if (reading.comparison.unavailable)
            status = Text::tr("Matching unavailable");
        else if (reading.comparison.ready) {
            const double trim_db = 20 * std::log10(std::max(reading.comparison_gain, 1e-12F));
            status = Text::tr("Matched · %1 dB").arg(locale().toString(trim_db, 'f', 1));
        } else
            status = Text::tr("Listening to match…");
    }

    comparison_->setText(status);
}

} // namespace wiola::gui
