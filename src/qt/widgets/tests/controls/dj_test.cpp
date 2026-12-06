#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <qt/localization/localization.hpp>
#include <qt/widgets/appearance/theme.hpp>
#include <qt/widgets/controls/dj/decibel_fader.hpp>
#include <qt/widgets/controls/dj/panel.hpp>
#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/app/playback/sound_tools_control.hpp>
#include <wiola/qt/storage/settings.hpp>
#include <wiola/qt/storage/sound_tools_store.hpp>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalSpy>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionGroupBox>
#include <QStyleOptionSlider>
#include <QTimer>

#include <stdexcept>
#include <vector>

namespace {

using namespace wiola;
using namespace wiola::gui;

class DjUi : public wiola::testing::GuiInteraction {
protected:
    app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    QSettings settings{data_.filePath("dj.ini"), QSettings::IniFormat};
    platform::qt::QtSettingsAdapter writer{settings};
    app::EqualizerControl equalizer{playback, writer};
    platform::qt::QtSoundToolsStore filter_store{settings};
    app::SoundToolsControl filters{playback.sound_tools(), filter_store};
};

TEST_F(DjUi, ToneAndFiltersAreVisibleTogetherWithoutChangingPagesOrAudio)
{
    DjPanel panel{equalizer, filters, nullptr};
    watch(panel);
    panel.show();
    const auto original = filters.settings();

    for (const auto* name : {"djBass", "djWarmth", "djBrightness", "djDeesser", "djCompression",
             "djRumbleCut", "djResetTone", "djResetFilters"}) {
        auto* widget = panel.findChild<QWidget*>(name);
        ASSERT_NE(widget, nullptr) << name;
        EXPECT_TRUE(widget->isVisible()) << name;
    }
    auto* bass = panel.findChild<QSlider*>("djBass");
    auto* deesser = panel.findChild<QGroupBox*>("djDeesser");
    EXPECT_LT(bass->mapTo(&panel, QPoint{}).x(), deesser->mapTo(&panel, QPoint{}).x());
    EXPECT_EQ(filters.settings(), original);
}

TEST_F(DjUi, FilterCardsKeepNativeToggleHitTestingAndControlsInsideTheirBoundsInEveryTheme)
{
    for (const auto& preset : theme_presets()) {
        ASSERT_TRUE(filters.reset());
        DjPanel panel{equalizer, filters, nullptr};
        const auto colors = theme_colors(preset.palette);
        panel.setPalette(theme_palette(colors));
        panel.setStyleSheet(theme_stylesheet(colors, preset.style));
        panel.show();
        QCoreApplication::processEvents();

        for (auto* label : panel.findChildren<QLabel*>()) {
            if (label->isVisible() && label->wordWrap())
                EXPECT_GE(label->height(), label->heightForWidth(label->width())) << preset.key;
        }
        const auto* frequency = panel.findChild<QDoubleSpinBox*>("djRumbleFrequency");
        const auto* input = frequency->findChild<QLineEdit*>();
        EXPECT_GE(
            input->contentsRect().width(), input->fontMetrics().horizontalAdvance(input->text())
        ) << preset.key;

        auto* deesser = panel.findChild<QGroupBox*>("djDeesser");
        auto* amount = panel.findChild<QSlider*>("djDeesserAmount");
        EXPECT_FALSE(amount->isEnabled()) << preset.key;
        EXPECT_TRUE(
            deesser->rect().contains(QRect{amount->mapTo(deesser, QPoint{}), amount->size()})
        ) << preset.key;

        QStyleOptionGroupBox option;
        option.initFrom(deesser);
        option.text = deesser->title();
        option.subControls = QStyle::SC_GroupBoxCheckBox | QStyle::SC_GroupBoxLabel |
            QStyle::SC_GroupBoxFrame | QStyle::SC_GroupBoxContents;
        const auto toggle = deesser->style()->subControlRect(QStyle::CC_GroupBox, &option,
            QStyle::SC_GroupBoxCheckBox, deesser);
        ASSERT_TRUE(deesser->rect().contains(toggle)) << preset.key;

        QTest::mouseClick(deesser, Qt::LeftButton, Qt::NoModifier, toggle.center());
        EXPECT_TRUE(filters.settings().deesser.enabled) << preset.key;
        EXPECT_TRUE(amount->isEnabled()) << preset.key;

        panel.findChild<QCheckBox*>("djFiltersEnabled")->setChecked(false);
        EXPECT_FALSE(amount->isEnabled()) << preset.key;
        EXPECT_TRUE(filters.settings().deesser.enabled) << preset.key;
    }
}

QRect fader_handle(const QSlider& slider, int value)
{
    QStyleOptionSlider option;
    option.initFrom(&slider);
    option.orientation = slider.orientation();
    option.minimum = slider.minimum();
    option.maximum = slider.maximum();
    option.sliderPosition = option.sliderValue = value;
    option.upsideDown = !slider.invertedAppearance();
    return slider.style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle,
        &slider);
}

TEST_F(DjUi, ToneFadersStayCompactWhenTheWindowGrowsAndScaleWithTheFont)
{
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    auto* bass = panel.findChild<QSlider*>("djBass");
    ASSERT_TRUE(wiola::testing::await_gui([&] {
        return bass->height() == bass->sizeHint().height();
    }));
    const auto compact = bass->size();

    panel.resize(panel.width(), panel.height() * 2);
    QCoreApplication::processEvents();
    EXPECT_EQ(bass->size(), compact);
    EXPECT_EQ(bass->minimumSizeHint(), bass->sizeHint());

    auto font = panel.font();
    font.setPointSize(font.pointSize() * 2);
    panel.setFont(font);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return bass->height() > compact.height(); }));
    EXPECT_EQ(bass->height(), bass->sizeHint().height());
}

TEST_F(DjUi, ToneHandleHitTestingAndKeyboardKeepNativeSliderGestures)
{
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    auto* bass = panel.findChild<QSlider*>("djBass");
    QCoreApplication::processEvents();
    const auto handle = fader_handle(*bass, 0).center();
    const auto target = fader_handle(*bass, 30).center();

    QTest::mousePress(bass, Qt::LeftButton, Qt::NoModifier, handle);
    ASSERT_TRUE(bass->isSliderDown());
    QTest::mouseMove(bass, target);
    QTest::mouseRelease(bass, Qt::LeftButton, Qt::NoModifier, target);
    EXPECT_FALSE(bass->isSliderDown());
    EXPECT_NEAR(equalizer.program().tones.bass, 3.F, .1F);

    ASSERT_TRUE(equalizer.undo());
    EXPECT_EQ(equalizer.program().tones, audio::ToneSettings{});
    ASSERT_TRUE(wiola::testing::await_gui([&] { return bass->value() == 0; }));
    QTest::keyClick(bass, Qt::Key_Up);
    EXPECT_EQ(equalizer.program().tones.bass, .1F);
}

TEST_F(DjUi, ToneScaleShowsOnlyTheBoostOrCutFromZeroInEveryTheme)
{
    for (const auto& preset : theme_presets()) {
        const auto colors = theme_colors(preset.palette);
        DecibelFader fader;
        fader.setPalette(theme_palette(colors));
        fader.setStyleSheet(theme_stylesheet(colors, preset.style));
        fader.setRange(-60, 60);
        fader.resize(fader.sizeHint());
        fader.show();
        QCoreApplication::processEvents();
        const auto upper = fader_handle(fader, 15).center();
        const auto lower = fader_handle(fader, -15).center();
        const auto neutral = fader.grab().toImage();

        fader.setValue(30);
        const auto boost = fader.grab().toImage();
        EXPECT_EQ(boost.pixelColor(upper), colors.accent) << preset.key;
        EXPECT_EQ(boost.pixelColor(lower), neutral.pixelColor(lower)) << preset.key;
        EXPECT_NE(boost.pixelColor(upper), neutral.pixelColor(upper)) << preset.key;

        fader.setValue(-30);
        const auto cut = fader.grab().toImage();
        EXPECT_EQ(cut.pixelColor(lower), colors.accent) << preset.key;
        EXPECT_EQ(cut.pixelColor(upper), neutral.pixelColor(upper)) << preset.key;

        fader.setDisabled(true);
        EXPECT_NE(fader.grab().toImage(), cut) << preset.key;
        QTest::keyClick(&fader, Qt::Key_Up);
        EXPECT_EQ(fader.value(), -30);
    }
}

TEST_F(DjUi, FadersShareSavedEqualizerHistoryWithoutChangingManualBands)
{
    DjPanel panel{equalizer, filters, nullptr};
    watch(panel);
    panel.show();
    auto* bass = panel.findChild<QSlider*>("djBass");
    ASSERT_NE(bass, nullptr);
    EXPECT_EQ(bass->orientation(), Qt::Vertical);
    const auto original = equalizer.program();

    bass->setSliderDown(true);
    bass->setValue(35);
    bass->setSliderDown(false);
    EXPECT_EQ(equalizer.program().tones.bass, 3.5F);
    EXPECT_EQ(equalizer.program().bands, original.bands);
    EXPECT_TRUE(equalizer.can_undo());

    app::EqualizerControl restored{playback, writer};
    restored.apply_restored(writer.read({}, playback.equalizer_config()));
    EXPECT_EQ(restored.program().tones, equalizer.program().tones);
    panel.findChild<QPushButton*>("djResetTone")->click();
    EXPECT_EQ(equalizer.program().tones, audio::ToneSettings{});
    EXPECT_EQ(equalizer.program().bands, original.bands);
}

TEST_F(DjUi, ClosingWhileAFaderIsHeldFinishesItsUndoGesture)
{
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    auto* bass = panel.findChild<QSlider*>("djBass");
    bass->setSliderDown(true);
    bass->setValue(20);
    panel.close();

    EXPECT_FALSE(bass->isSliderDown());
    EXPECT_TRUE(equalizer.can_undo());
    EXPECT_TRUE(equalizer.undo());
    EXPECT_EQ(equalizer.program().tones, audio::ToneSettings{});
}

TEST_F(DjUi, OpeningAndClosingDoNotChangeAudioAndReopeningShowsExternalEdits)
{
    DjPanel panel{equalizer, filters, nullptr};
    watch(panel);
    const auto original = equalizer.workspace();
    panel.show();
    panel.close();
    EXPECT_EQ(equalizer.workspace(), original);

    auto changed = equalizer.program();
    changed.tones.warmth = -2;
    ASSERT_TRUE(equalizer.apply_program(changed));
    panel.show();
    EXPECT_EQ(panel.findChild<QSlider*>("djWarmth")->value(), -20);

    changed.tones.brightness = 1;
    ASSERT_TRUE(equalizer.apply_program(changed));
    ASSERT_TRUE(wiola::testing::await_gui([&] {
        return panel.findChild<QSlider*>("djBrightness")->value() == 10;
    }));
}

TEST_F(DjUi, BypassedToneFadersExplainTheirDependencyAndCanRequestTheEqualizer)
{
    equalizer.set_enabled(false);
    DjPanel panel{equalizer, filters, nullptr};
    watch(panel);
    panel.show();
    EXPECT_FALSE(panel.findChild<QSlider*>("djBass")->isEnabled());
    QSignalSpy requested{&panel, &DjPanel::equalizer_requested};

    panel.findChild<QPushButton*>("djOpenEqualizer")->click();
    EXPECT_EQ(requested.count(), 1);
    EXPECT_FALSE(equalizer.enabled());
}

TEST_F(DjUi, LiveLanguageSelectionPreservesToneAndUpdatesItsHeading)
{
    Localization language{settings, {"en"}};
    DjPanel panel{equalizer, filters, nullptr};
    watch(panel);
    panel.show();
    panel.findChild<QSlider*>("djBass")->setValue(15);
    const auto before = equalizer.workspace();

    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(panel.windowTitle(), QString::fromUtf8("DJ-инструменты"));
    EXPECT_EQ(panel.findChild<QLabel*>("djToneTitle")->text(), QString::fromUtf8("Тембр"));
    EXPECT_EQ(equalizer.workspace(), before);
}

TEST_F(DjUi, FiltersPersistIndependentlyAndResetKeepsToneAndManualBands)
{
    auto tone = equalizer.program();
    tone.tones.bass = 2;
    ASSERT_TRUE(equalizer.apply_program(tone));
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    EXPECT_FALSE(panel.findChild<QGroupBox*>("djDeesser")->isChecked());

    panel.findChild<QGroupBox*>("djDeesser")->setChecked(true);
    panel.findChild<QGroupBox*>("djCompression")->setChecked(true);
    panel.findChild<QGroupBox*>("djRumbleCut")->setChecked(true);
    panel.findChild<QSlider*>("djDeesserAmount")->setValue(70);
    panel.findChild<QSlider*>("djCompressionAmount")->setValue(20);
    panel.findChild<QSlider*>("djDeesserFrequency")->setValue(5000);
    panel.findChild<QDoubleSpinBox*>("djRumbleFrequency")->setValue(80);
    EXPECT_EQ(filters.settings().deesser.amount, .7F);
    EXPECT_EQ(filters.settings().compression.amount, .2F);
    EXPECT_EQ(filters.settings().deesser.frequency, units::Frequency{5000});
    EXPECT_EQ(filters.settings().rumble.frequency, units::Frequency{80});
    EXPECT_EQ(filter_store.read_sound_tools(), filters.settings());
    EXPECT_EQ(equalizer.program(), tone);

    panel.findChild<QCheckBox*>("djFiltersEnabled")->setChecked(false);
    EXPECT_FALSE(panel.findChild<QGroupBox*>("djDeesser")->isEnabled());
    EXPECT_TRUE(filters.settings().deesser.enabled);
    panel.findChild<QCheckBox*>("djFiltersEnabled")->setChecked(true);
    EXPECT_TRUE(panel.findChild<QGroupBox*>("djDeesser")->isEnabled());
    panel.findChild<QPushButton*>("djResetFilters")->click();
    EXPECT_EQ(filters.settings(), audio::SoundToolsSettings{});
    EXPECT_EQ(equalizer.program(), tone);
}

TEST_F(DjUi, HissSliderUsesNativeBoundsAndKeepsSettingsAcrossResetPollingAndTranslation)
{
    Localization language{settings, {"en"}};
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    auto* sound = panel.findChild<QSlider*>("djDeesserFrequency");
    auto* readout = panel.findChild<QLabel*>("djDeesserFrequencyValue");
    ASSERT_NE(sound, nullptr);
    ASSERT_NE(readout, nullptr);
    EXPECT_EQ(sound->minimum(), audio::DeEsserSettings::minimum_frequency.hz());
    EXPECT_EQ(sound->maximum(), audio::DeEsserSettings::maximum_frequency.hz());
    EXPECT_EQ(sound->accessibleName(), "Sound to soften");
    const auto original = filters.settings();

    panel.findChild<QGroupBox*>("djDeesser")->setChecked(true);
    sound->setValue(5300);
    EXPECT_EQ(filters.settings().deesser.frequency, units::Frequency{5300});
    EXPECT_EQ(filters.settings().deesser.amount, original.deesser.amount);
    EXPECT_EQ(filter_store.read_sound_tools(), filters.settings());
    EXPECT_TRUE(readout->text().contains(sound->locale().toString(5300.0, 'f', 0)));

    QSignalSpy ticks{panel.findChild<QTimer*>("djRefresh"), &QTimer::timeout};
    ASSERT_TRUE(ticks.wait());
    EXPECT_EQ(sound->value(), 5300);
    const auto before_translation = filters.settings();
    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(sound->accessibleName(), QString::fromUtf8("Какой звук смягчить"));
    EXPECT_TRUE(readout->text().contains(QString::fromUtf8("Гц")));
    EXPECT_EQ(filters.settings(), before_translation);

    panel.findChild<QPushButton*>("djResetFilters")->click();
    EXPECT_EQ(sound->value(), original.deesser.frequency.hz());
    EXPECT_EQ(filters.settings(), original);
}

TEST_F(DjUi, DisplayPollingKeepsAnUncommittedFrequencyDraft)
{
    auto value = filters.settings();
    value.rumble.enabled = true;
    ASSERT_TRUE(filters.apply(value));
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    auto* frequency = panel.findChild<QDoubleSpinBox*>("djRumbleFrequency");
    auto* input = frequency->findChild<QLineEdit*>();
    frequency->setFocus();
    input->selectAll();
    QTest::keyClicks(input, "55");
    const auto draft = input->text();

    QSignalSpy ticks{panel.findChild<QTimer*>("djRefresh"), &QTimer::timeout};
    ASSERT_TRUE(ticks.wait());
    EXPECT_EQ(input->text(), draft);
    EXPECT_EQ(filters.settings().rumble.frequency, units::Frequency{40});
    QTest::keyClick(input, Qt::Key_Return);
    EXPECT_EQ(filters.settings().rumble.frequency, units::Frequency{55});
}

TEST_F(DjUi, RejectedLateFilterSignalsRestoreTheAcceptedControls)
{
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    panel.findChild<QGroupBox*>("djDeesser")->setChecked(true);
    const auto accepted = filters.settings();
    auto* amount = panel.findChild<QSlider*>("djDeesserAmount");
    ASSERT_TRUE(QMetaObject::invokeMethod(amount, "valueChanged", Q_ARG(int, 200)));

    EXPECT_EQ(filters.settings(), accepted);
    EXPECT_EQ(amount->value(), 50);
    EXPECT_TRUE(panel.findChild<QLabel*>("djStatus")->text().contains("Could not apply"));
}

TEST_F(DjUi, SavingFailureReportsTheAudibleStateAndKeepsResetAvailable)
{
    class FailedStore final : public app::SoundToolsStore {
    public:
        bool fail{true};
        audio::SoundToolsSettings value;

        audio::SoundToolsSettings read_sound_tools() const override { return value; }

        void write_sound_tools(const audio::SoundToolsSettings& next) override
        {
            if (fail)
                throw std::runtime_error{"store unavailable"};
            value = next;
        }
    } store;

    app::SoundToolsControl failed{playback.sound_tools(), store};
    DjPanel panel{equalizer, failed, nullptr};
    panel.show();
    panel.findChild<QGroupBox*>("djDeesser")->setChecked(true);
    EXPECT_TRUE(failed.settings().deesser.enabled);
    EXPECT_TRUE(panel.findChild<QLabel*>("djStatus")->text().contains("could not be saved"));
    EXPECT_TRUE(panel.findChild<QLabel*>("djStatus")->isVisible());

    panel.findChild<QPushButton*>("djResetFilters")->click();
    EXPECT_EQ(failed.settings(), audio::SoundToolsSettings{});
    store.fail = false;
    panel.findChild<QGroupBox*>("djCompression")->setChecked(true);
    EXPECT_EQ(store.value, failed.settings());
    EXPECT_TRUE(panel.findChild<QLabel*>("djStatus")->text().isEmpty());
    EXPECT_TRUE(panel.findChild<QLabel*>("djStatus")->isHidden());
}

TEST_F(DjUi, ReadingsDescribeReductionAndWaitForSuitableLowRateAudio)
{
    auto value = filters.settings();
    value.deesser.enabled = value.compression.enabled = true;
    ASSERT_TRUE(filters.apply(value));
    auto stage = playback.sound_tools();
    audio::Stage::configure(stage, {});
    DjPanel panel{equalizer, filters, nullptr};
    panel.show();
    std::vector<float> samples(48000 * 2);
    for (std::size_t frame = 0; frame < samples.size() / 2; ++frame)
        samples[frame * 2] = samples[frame * 2 + 1] = frame % 2 ? .8F : -.8F;
    stage->process(samples);
    ASSERT_TRUE(wiola::testing::await_gui([&] {
        return panel.findChild<QLabel*>("djDeesserReading")->text().contains("Last reduction");
    }));
    EXPECT_GT(filters.readings().deessing_db, 0);
    EXPECT_GT(filters.readings().compression_db, 0);

    audio::Stage::configure(stage, {.sample_rate = units::Frequency{8000}});
    stage->process(samples);
    ASSERT_TRUE(wiola::testing::await_gui([&] {
        return panel.findChild<QLabel*>("djDeesserReading")->text() == "Waiting for suitable audio";
    }));
    EXPECT_TRUE(filters.settings().deesser.enabled);
}

TEST_F(DjUi, WholeWindowCanScrollToResetAtLargeFontsAndKeepsRussianLabelsLive)
{
    Localization language{settings, {"en"}};
    DjPanel panel{equalizer, filters, nullptr};
    auto font = panel.font();
    font.setPointSize(24);
    panel.setFont(font);
    panel.resize(480, 400);
    panel.show();
    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(panel.findChild<QCheckBox*>("djFiltersEnabled")->text(),
        QString::fromUtf8("Дополнительные фильтры"));
    auto* open = panel.findChild<QPushButton*>("djOpenEqualizer");
    ASSERT_TRUE(wiola::testing::await_gui([&] {
        return open->width() >= open->sizeHint().width();
    }));
    auto* viewport = panel.findChild<QScrollArea*>("djWindowScroll");
    auto* reset = panel.findChild<QPushButton*>("djResetFilters");
    viewport->ensureWidgetVisible(reset);
    QCoreApplication::processEvents();
    EXPECT_GE(reset->height(), reset->sizeHint().height());
    reset->click();
    EXPECT_EQ(filters.settings(), audio::SoundToolsSettings{});
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
