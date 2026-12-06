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

#include <qt/localization/text.hpp>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <cmath>
#include <exception>
#include <utility>

namespace wiola::gui {
namespace {

void description(QVBoxLayout& layout, Text::Renderer text)
{
    auto* label = Text::make<QLabel>(layout.parentWidget(), std::move(text));
    label->setWordWrap(true);
    label->setProperty("appearanceRole", "supporting");
    layout.addWidget(label);
}

void strength_row(QVBoxLayout& layout, QSlider& slider, QLabel& value)
{
    auto* row = new QHBoxLayout;
    auto* label = Text::make<QLabel>(&slider, [] { return Text::tr("Strength"); });
    label->setBuddy(&slider);
    slider.setRange(0, 100);
    slider.setPageStep(10);
    Text::bind(slider, &QWidget::setAccessibleName, [] { return Text::tr("Strength"); });
    row->addWidget(label);
    row->addStretch();
    row->addWidget(&value);
    layout.addLayout(row);
    layout.addWidget(&slider);
}

void frequency_row(QVBoxLayout& layout, QDoubleSpinBox& spin, Text::Renderer name,
    units::Frequency minimum, units::Frequency maximum, double step_hz)
{
    spin.setRange(minimum.hz(), maximum.hz());
    spin.setDecimals(0);
    spin.setKeyboardTracking(false);
    spin.setSingleStep(step_hz);
    auto* label = Text::make<QLabel>(&spin, std::move(name));
    label->setBuddy(&spin);
    Text::bind(spin, &QWidget::setAccessibleName, [label] { return label->text(); });
    Text::bind(spin, &QDoubleSpinBox::setSuffix, [] { return Text::tr(" Hz"); });
    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->addRow(label, &spin);
    layout.addLayout(form);
}

} // namespace

DjFilterControls::DjFilterControls(app::SoundToolsControl& control, QWidget* parent)
    : QWidget(parent)
    , control_{control}
    , enabled_{Text::make<QCheckBox>(this, [] { return Text::tr("Additional filters"); })}
    , deesser_{Text::make<QGroupBox>(this, [] { return Text::tr("De-esser · soften S / SH"); })}
    , compression_{Text::make<QGroupBox>(this, [] { return Text::tr("Gentle compression"); })}
    , rumble_{Text::make<QGroupBox>(this, [] { return Text::tr("Rumble cut"); })}
    , deess_amount_{new QSlider{Qt::Horizontal, this}}
    , compression_amount_{new QSlider{Qt::Horizontal, this}}
    , deess_frequency_{new QSlider{Qt::Horizontal, this}}
    , deess_frequency_value_{new QLabel{this}}
    , rumble_frequency_{new QDoubleSpinBox{this}}
    , deess_value_{new QLabel{this}}
    , compression_value_{new QLabel{this}}
    , deess_reading_{new QLabel{this}}
    , compression_reading_{new QLabel{this}}
{
    enabled_->setObjectName("djFiltersEnabled");
    deesser_->setObjectName("djDeesser");
    compression_->setObjectName("djCompression");
    rumble_->setObjectName("djRumbleCut");
    deess_amount_->setObjectName("djDeesserAmount");
    compression_amount_->setObjectName("djCompressionAmount");
    deess_frequency_->setObjectName("djDeesserFrequency");
    rumble_frequency_->setObjectName("djRumbleFrequency");
    deess_reading_->setObjectName("djDeesserReading");
    compression_reading_->setObjectName("djCompressionReading");
    Text::bind(*enabled_, &QWidget::setToolTip, [] {
        return Text::tr("Bypass these filters without forgetting their settings. Tone faders and "
                        "manual EQ are kept.");
    });

    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    auto* heading = new QHBoxLayout;
    enabled_->setProperty("appearanceRole", "sectionTitle");
    heading->addWidget(enabled_);
    heading->addStretch();
    layout->addLayout(heading);

    auto* deess_layout = new QVBoxLayout{deesser_};
    description(*deess_layout, [] {
        return Text::tr("Reduce excessive S and SH sounds. Bright instruments such as cymbals may "
                        "also become softer.");
    });
    strength_row(*deess_layout, *deess_amount_, *deess_value_);
    auto* sound = Text::make<QLabel>(this, [] { return Text::tr("Sound to soften"); });
    sound->setBuddy(deess_frequency_);
    deess_frequency_->setRange(static_cast<int>(audio::DeEsserSettings::minimum_frequency.hz()),
        static_cast<int>(audio::DeEsserSettings::maximum_frequency.hz()));
    deess_frequency_->setSingleStep(100);
    deess_frequency_->setPageStep(1000);
    Text::bind(*deess_frequency_, &QWidget::setAccessibleName, [sound] { return sound->text(); });
    Text::bind(*deess_frequency_, &QWidget::setToolTip, [] {
        return Text::tr("Play a passage with sharp S or SH sounds, then slide until they soften. "
                        "Strength controls how much is reduced. Cymbals may also become softer.");
    });
    auto* sound_heading = new QHBoxLayout;
    sound_heading->addWidget(sound);
    sound_heading->addStretch();
    sound_heading->addWidget(deess_frequency_value_);
    deess_frequency_value_->setObjectName("djDeesserFrequencyValue");
    deess_layout->addLayout(sound_heading);
    deess_layout->addWidget(deess_frequency_);
    auto* sound_range = new QHBoxLayout;
    sound_range->addWidget(Text::make<QLabel>(this, [] { return Text::tr("Lower hiss (SH)"); }));
    sound_range->addStretch();
    sound_range->addWidget(Text::make<QLabel>(this, [] { return Text::tr("Higher hiss (S)"); }));
    deess_layout->addLayout(sound_range);
    deess_layout->addWidget(deess_reading_);

    auto* compression_layout = new QVBoxLayout{compression_};
    description(*compression_layout,
        [] { return Text::tr("Tame loud peaks gently. Quiet passages are not made louder."); });
    strength_row(*compression_layout, *compression_amount_, *compression_value_);
    compression_layout->addWidget(compression_reading_);

    auto* rumble_layout = new QVBoxLayout{rumble_};
    description(*rumble_layout, [] {
        return Text::tr("Reduce deep rumble. Higher cutoffs can also thin bass instruments.");
    });
    frequency_row(
        *rumble_layout, *rumble_frequency_, [] { return Text::tr("Cutoff frequency"); },
        audio::RumbleCutSettings::minimum_frequency, audio::RumbleCutSettings::maximum_frequency, 5
    );

    for (auto* filter : {deesser_, compression_, rumble_}) {
        filter->setProperty("appearanceRole", "effectCard");
        filter->setCheckable(true);
    }
    auto* cards = new QGridLayout;
    cards->addWidget(deesser_, 0, 0, 1, 2);
    cards->addWidget(compression_, 1, 0);
    cards->addWidget(rumble_, 1, 1);
    cards->setColumnStretch(0, 1);
    cards->setColumnStretch(1, 1);
    layout->addLayout(cards);

    for (auto* reading : {deess_reading_, compression_reading_}) {
        reading->setProperty("appearanceRole", "supporting");
        reading->setAlignment(Qt::AlignTrailing);
    }
    auto* reset = Text::make<QPushButton>(this, [] { return Text::tr("Reset filters"); });
    reset->setObjectName("djResetFilters");
    reset->setProperty("appearanceRole", "quiet");
    Text::bind(*reset, &QWidget::setToolTip, [] {
        return Text::tr("Turn off all additional filters and restore their safe starting values. "
                        "Tone faders and manual EQ are kept.");
    });
    heading->addWidget(reset);
    layout->addStretch();

    connect(enabled_, &QCheckBox::toggled, this,
        [this](bool on) { change([on](auto& value) { value.enabled = on; }); });
    connect(deesser_, &QGroupBox::toggled, this,
        [this](bool on) { change([on](auto& value) { value.deesser.enabled = on; }); });
    connect(compression_, &QGroupBox::toggled, this,
        [this](bool on) { change([on](auto& value) { value.compression.enabled = on; }); });
    connect(rumble_, &QGroupBox::toggled, this,
        [this](bool on) { change([on](auto& value) { value.rumble.enabled = on; }); });
    connect(deess_amount_, &QSlider::valueChanged, this, [this](int amount) {
        change([amount](auto& value) { value.deesser.amount = amount / 100.F; });
    });
    connect(compression_amount_, &QSlider::valueChanged, this, [this](int amount) {
        change([amount](auto& value) { value.compression.amount = amount / 100.F; });
    });
    connect(deess_frequency_, &QSlider::valueChanged, this, [this](int hz) {
        change([hz](auto& value) {
            value.deesser.frequency = units::Frequency{static_cast<double>(hz)};
        });
    });
    connect(rumble_frequency_, &QDoubleSpinBox::valueChanged, this, [this](double hz) {
        change([hz](auto& value) { value.rumble.frequency = units::Frequency{hz}; });
    });
    connect(reset, &QPushButton::clicked, this,
        [this] { run([this] { return control_.reset(); }); });
    Text::on_change(*this, [this] {
        shown_.reset();
        refresh();
    });
}

void DjFilterControls::change(const std::function<void(audio::SoundToolsSettings&)>& edit)
{
    auto proposed = control_.settings();
    edit(proposed);
    run([&] { return control_.apply(proposed); });
}

void DjFilterControls::run(const std::function<bool()>& command)
{
    QString error;
    try {
        if (!command())
            error = Text::tr("Could not apply these filter settings.");
    } catch (const std::exception&) {
        error =
            Text::tr("The sound changed but could not be saved. Reset filters remains available.");
    }
    shown_.reset();
    refresh();
    emit changed();
    if (!error.isEmpty())
        emit failed(error);
}

void DjFilterControls::refresh()
{
    const auto value = control_.settings();
    if (!shown_ || *shown_ != value) {
        const QSignalBlocker enabled{enabled_}, deesser{deesser_}, compression{compression_},
            rumble{rumble_}, deess_amount{deess_amount_}, compression_amount{compression_amount_},
            deess_frequency{deess_frequency_}, rumble_frequency{rumble_frequency_};
        enabled_->setChecked(value.enabled);
        deesser_->setChecked(value.deesser.enabled);
        compression_->setChecked(value.compression.enabled);
        rumble_->setChecked(value.rumble.enabled);
        deess_amount_->setValue(static_cast<int>(std::lround(100 * value.deesser.amount)));
        compression_amount_->setValue(
            static_cast<int>(std::lround(100 * value.compression.amount))
        );
        deess_frequency_->setValue(static_cast<int>(std::lround(value.deesser.frequency.hz())));
        deess_frequency_value_->setText(
            Text::tr("%1 Hz").arg(locale().toString(value.deesser.frequency.hz(), 'f', 0))
        );
        rumble_frequency_->setValue(value.rumble.frequency.hz());
        deess_value_->setText(Text::tr("%1%").arg(locale().toString(deess_amount_->value())));
        compression_value_->setText(
            Text::tr("%1%").arg(locale().toString(compression_amount_->value()))
        );
        for (auto* filter : {deesser_, compression_, rumble_})
            filter->setEnabled(value.enabled);
        shown_ = value;
    }
    const auto reading = control_.readings();
    deess_reading_->setText(!value.enabled || !value.deesser.enabled ? Text::tr("Off")
            : reading.deesser_available
            ? Text::tr("Last reduction: %1 dB").arg(locale().toString(reading.deessing_db, 'f', 1))
            : Text::tr("Waiting for suitable audio"));
    compression_reading_->setText(!value.enabled || !value.compression.enabled
            ? Text::tr("Off")
            : Text::tr("Last reduction: %1 dB")
                  .arg(locale().toString(reading.compression_db, 'f', 1)));
}

} // namespace wiola::gui
