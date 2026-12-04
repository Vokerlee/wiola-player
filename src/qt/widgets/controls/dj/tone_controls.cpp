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

#include "tone_controls.hpp"

#include <qt/localization/text.hpp>

#include <QGridLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <cmath>
#include <exception>

namespace wiola::gui {

DjToneControls::DjToneControls(app::EqualizerControl& control, QWidget* parent)
    : QWidget{parent}
    , control_{control}
{
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    auto* tone_group = new QWidget{this};
    auto* tone_layout = new QVBoxLayout{tone_group};
    auto* tones = new QGridLayout;
    constexpr std::array keys{"djBass", "djWarmth", "djBrightness"};
    for (std::size_t index = 0; index < tones_.size(); ++index) {
        auto* label = Text::make<QLabel>(this, [index] {
            switch (index) {
            case 0:
                return Text::tr("Bass");
            case 1:
                return Text::tr("Warmth");
            default:
                return Text::tr("Brightness");
            }
        });
        auto* slider = new QSlider{Qt::Vertical, this};
        constexpr auto range = static_cast<int>(audio::ToneSettings::maximum_gain * 10);
        slider->setRange(-range, range);
        slider->setSingleStep(1);
        slider->setPageStep(10);
        slider->setTickPosition(QSlider::TicksBothSides);
        slider->setTickInterval(30);
        slider->setMinimumHeight(fontMetrics().height() * 8);
        slider->setObjectName(keys[index]);
        label->setBuddy(slider);
        Text::bind(*slider, &QWidget::setAccessibleName, [label] { return label->text(); });
        tones_[index] = slider;
        tone_values_[index] = new QLabel{this};
        const auto column = static_cast<int>(index);
        tones->addWidget(label, 0, column, Qt::AlignHCenter);
        tones->addWidget(slider, 1, column, Qt::AlignHCenter);
        tones->addWidget(tone_values_[index], 2, column, Qt::AlignHCenter);
        tones->setColumnStretch(column, 1);

        connect(slider, &QSlider::sliderPressed, this,
            [this] { run([this] { control_.begin_edit(); }); });
        connect(slider, &QSlider::sliderReleased, this,
            [this] { run([this] { control_.finish_edit(); }); });
        connect(slider, &QSlider::valueChanged, this, [this, index](int value) {
            run([this, index, value] {
                auto program = control_.program();
                std::array<float*, 3> values{&program.tones.bass, &program.tones.warmth,
                    &program.tones.brightness};
                *values[index] = value / 10.F;
                if (!control_.apply_program(program))
                    emit failed(Text::tr("Could not apply these filter settings."));
            });
        });
    }
    auto* reset = Text::make<QPushButton>(this, [] { return Text::tr("Reset tone"); });
    reset->setObjectName("djResetTone");
    Text::bind(*reset, &QWidget::setToolTip, [] {
        return Text::tr(
            "Reset Bass, Warmth and Brightness. Manual bands are kept. Undo restores changes."
        );
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        run([this] {
            auto program = control_.program();
            program.tones = {};
            static_cast<void>(control_.apply_program(program));
        });
    });
    tone_layout->addLayout(tones);
    tone_layout->addWidget(reset, 0, Qt::AlignTrailing);
    layout->addWidget(tone_group);

    Text::on_change(*this, [this] { refresh(); });
    refresh();
}

void DjToneControls::run(const std::function<void()>& command)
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

void DjToneControls::hideEvent(QHideEvent* event)
{
    for (auto* slider : tones_)
        slider->setSliderDown(false);
    QWidget::hideEvent(event);
}

void DjToneControls::refresh()
{
    const auto tone = control_.program().tones;
    const std::array values{tone.bass, tone.warmth, tone.brightness};
    for (std::size_t index = 0; index < tones_.size(); ++index) {
        const QSignalBlocker block{tones_[index]};
        tones_[index]->setValue(static_cast<int>(std::lround(10 * values[index])));
        tone_values_[index]->setText(Text::tr("%1 dB").arg(locale().toString(values[index], 'f',
            1)));
    }
    setEnabled(control_.enabled());
}

} // namespace wiola::gui
