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

#include "band_editor.hpp"

#include <qt/localization/text.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>

#include <algorithm>

namespace wiola::gui {

QString EqualizerBandEditor::filter_name(audio::FilterKind kind)
{
    switch (kind) {
    case audio::FilterKind::bell:
        return Text::tr("Bell");
    case audio::FilterKind::low_shelf:
        return Text::tr("Low shelf");
    case audio::FilterKind::high_shelf:
        return Text::tr("High shelf");
    case audio::FilterKind::high_pass:
        return Text::tr("High-pass");
    case audio::FilterKind::low_pass:
        return Text::tr("Low-pass");
    case audio::FilterKind::notch:
        return Text::tr("Notch");
    }
    return Text::tr("Unknown filter");
}

EqualizerBandEditor::EqualizerBandEditor(QWidget* parent)
    : QWidget{parent}
    , kind_{new QComboBox{this}}
    , frequency_{new QDoubleSpinBox{this}}
    , gain_{new QDoubleSpinBox{this}}
    , quality_{new QDoubleSpinBox{this}}
    , enabled_{Text::make<QCheckBox>(this, [] { return Text::tr("Band enabled"); })}
    , notice_{new QLabel{this}}
{
    setObjectName("equalizerBandEditor");
    kind_->setObjectName("equalizerBandType");
    frequency_->setObjectName("equalizerBandFrequency");
    gain_->setObjectName("equalizerBandGain");
    quality_->setObjectName("equalizerBandQuality");
    enabled_->setObjectName("equalizerBandEnabled");
    auto* form = new QFormLayout{this};
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto row = [&](Text::Renderer text, QWidget* field) {
        auto* label = Text::make<QLabel>(this, text);
        label->setBuddy(field);
        Text::bind(*field, &QWidget::setAccessibleName, std::move(text));
        form->addRow(label, field);
    };
    row([] { return Text::tr("Filter type"); }, kind_);
    row([] { return Text::tr("Frequency (Hz)"); }, frequency_);
    row([] { return Text::tr("Gain (dB)"); }, gain_);
    row([] { return Text::tr("Q (width)"); }, quality_);
    form->addRow(enabled_);
    notice_->setObjectName("equalizerBandNotice");
    notice_->setWordWrap(true);
    Text::bind(*notice_, &QLabel::setText, [] {
        return Text::tr(
            "This band is inactive at the current sample rate. Its settings are preserved."
        );
    });
    form->addRow(notice_);
    frequency_->setDecimals(1);
    frequency_->setSingleStep(10.0);
    gain_->setDecimals(1);
    gain_->setSingleStep(0.5);
    quality_->setRange(audio::EqualizerProgram::minimum_quality,
        audio::EqualizerProgram::maximum_quality);
    quality_->setDecimals(2);
    quality_->setSingleStep(0.1);
    for (auto* field : {frequency_, gain_, quality_}) {
        field->setKeyboardTracking(false);
        field->setButtonSymbols(QAbstractSpinBox::PlusMinus);
    }
    frequency_->setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    connect(frequency_, &QDoubleSpinBox::valueChanged, this, [this] { edited(Field::frequency); });
    connect(gain_, &QDoubleSpinBox::valueChanged, this, [this] { edited(Field::gain); });
    connect(quality_, &QDoubleSpinBox::valueChanged, this, [this] { edited(Field::quality); });
    for (const auto kind :
        {audio::FilterKind::bell, audio::FilterKind::low_shelf, audio::FilterKind::high_shelf,
            audio::FilterKind::high_pass, audio::FilterKind::low_pass, audio::FilterKind::notch})
        kind_->addItem({}, static_cast<int>(kind));
    Text::on_change(*this, [this] { translate_types(); });
    connect(kind_, &QComboBox::currentIndexChanged, this, [this] { edited(Field::kind); });
    connect(enabled_, &QCheckBox::toggled, this, [this] { edited(Field::enabled); });
    set_band(std::nullopt, audio::EqualizerConfig{}.max_band_gain_db, false, 1.0);
}

void EqualizerBandEditor::translate_types()
{
    for (int index = 0; index < kind_->count(); ++index)
        kind_->setItemText(index,
            filter_name(static_cast<audio::FilterKind>(kind_->itemData(index).toInt())));
}

void EqualizerBandEditor::set_band(std::optional<audio::EqualizerBand> band, float gain_limit,
    bool active, double maximum_frequency)
{
    band_ = band;
    setEnabled(band.has_value());
    notice_->setVisible(band && band->enabled && !active);
    if (!band)
        return;

    const QSignalBlocker block_type{kind_}, block_frequency{frequency_}, block_gain{gain_},
        block_quality{quality_}, block_enabled{enabled_};
    kind_->setCurrentIndex(kind_->findData(static_cast<int>(band->kind)));
    frequency_->setRange(1.0, std::max(maximum_frequency, band->frequency.hz()));
    frequency_->setValue(band->frequency.hz());
    gain_->setRange(-gain_limit, gain_limit);
    gain_->setValue(band->gain_db);
    gain_->setEnabled(band->uses_gain());
    quality_->setValue(band->quality);
    enabled_->setChecked(band->enabled);
}

void EqualizerBandEditor::edited(Field field)
{
    if (!band_ || kind_->currentIndex() < 0)
        return;
    auto value = *band_;
    switch (field) {
    case Field::kind:
        value.kind = static_cast<audio::FilterKind>(kind_->currentData().toInt());
        break;
    case Field::frequency:
        value.frequency = units::Frequency{frequency_->value()};
        break;
    case Field::gain:
        value.gain_db = static_cast<float>(gain_->value());
        break;
    case Field::quality:
        value.quality = quality_->value();
        break;
    case Field::enabled:
        value.enabled = enabled_->isChecked();
        break;
    }
    emit band_edited(value);
}

} // namespace wiola::gui
