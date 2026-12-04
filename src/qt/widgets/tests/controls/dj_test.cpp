#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <qt/localization/localization.hpp>
#include <qt/widgets/controls/dj/panel.hpp>
#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/qt/storage/settings.hpp>

#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>
#include <QSlider>
#include <QTabWidget>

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
};

TEST_F(DjUi, FadersShareSavedEqualizerHistoryWithoutChangingManualBands)
{
    DjPanel panel{equalizer, nullptr};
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
    DjPanel panel{equalizer, nullptr};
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
    DjPanel panel{equalizer, nullptr};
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
    DjPanel panel{equalizer, nullptr};
    watch(panel);
    panel.show();
    EXPECT_FALSE(panel.findChild<QSlider*>("djBass")->isEnabled());
    QSignalSpy requested{&panel, &DjPanel::equalizer_requested};

    panel.findChild<QPushButton*>("djOpenEqualizer")->click();
    EXPECT_EQ(requested.count(), 1);
    EXPECT_FALSE(equalizer.enabled());
}

TEST_F(DjUi, LiveLanguageSelectionPreservesToneAndUpdatesThePageTitle)
{
    Localization language{settings, {"en"}};
    DjPanel panel{equalizer, nullptr};
    watch(panel);
    panel.show();
    panel.findChild<QSlider*>("djBass")->setValue(15);
    const auto before = equalizer.workspace();

    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(panel.windowTitle(), QString::fromUtf8("DJ-инструменты"));
    EXPECT_EQ(panel.findChild<QTabWidget*>("djPages")->tabText(0), QString::fromUtf8("Тембр"));
    EXPECT_EQ(equalizer.workspace(), before);
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
