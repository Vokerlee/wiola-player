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

#include <fakes/output.hpp>
#include <fakes/player_control.hpp>
#include <fakes/provider.hpp>
#include <qt/localization/localization.hpp>
#include <qt/widgets/appearance/theme.hpp>
#include <qt/widgets/controls/dj/panel.hpp>
#include <qt/widgets/controls/equalizer/band_editor.hpp>
#include <qt/widgets/controls/equalizer/panel.hpp>
#include <qt/widgets/controls/equalizer/preset_browser.hpp>
#include <qt/widgets/controls/equalizer/response_graph.hpp>
#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <qt/widgets/tests/support/modal_answer.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/app/playback/sound_tools_control.hpp>
#include <wiola/qt/storage/equalizer_preset_file.hpp>
#include <wiola/qt/storage/settings.hpp>
#include <wiola/qt/storage/sound_tools_store.hpp>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFocusEvent>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSlider>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {

using namespace wiola;
using namespace wiola::gui;
using wiola::testing::await_gui;

class ToneDecoder final : public media::AudioDecoder {
public:
    explicit ToneDecoder(pcm::StreamSpec spec = {})
        : AudioDecoder{spec, pcm::Frames{480000}}
    {
    }

private:
    media::Result<media::DecodeOutcome> decode(std::span<float> output, pcm::Frames count) override
    {
        for (std::size_t frame = 0; frame < count.count(); ++frame) {
            const double time =
                static_cast<double>(position_frames().count() + frame) / spec().sample_rate.hz();
            const auto value =
                static_cast<float>(0.3 * std::sin(2 * std::numbers::pi * 1000 * time) +
                    0.15 * std::sin(2 * std::numbers::pi * 100 * time) +
                    0.1 * std::sin(2 * std::numbers::pi * 7500 * time));
            for (std::size_t channel = 0; channel < spec().num_channels; ++channel)
                output[frame * spec().num_channels + channel] = value;
        }
        return media::DecodeOutcome{.frames = count};
    }

    media::Result<media::SeekOutcome> seek_frame(pcm::Frames target) override
    {
        return media::SeekOutcome{.target = target, .achieved = target};
    }
};

std::shared_ptr<media::MediaProvider> tones(pcm::StreamSpec spec = {})
{
    return wiola::testing::FakeMediaProvider::decoder_only([spec](const auto&, const auto&) {
        return media::DecoderOpenResult{std::make_unique<ToneDecoder>(spec)};
    });
}

struct ManualDevice {
    audio::Source* source{};
    wiola::testing::FakeOutput* device{};

    engine::OutputFactory factory()
    {
        return [this](audio::Source& stream) {
            source = &stream;
            auto output = std::make_unique<wiola::testing::FakeOutput>();
            device = output.get();
            return output;
        };
    }

    void advance(std::size_t frames = audio::SpectrumFeed::window_frames)
    {
        if (!source)
            return;
        std::array<float, 512> chunk{};
        for (std::size_t count = 0; count < frames;
            count += source->spec().frames_per(chunk.size()).count()) {
            const auto samples = source->render(chunk);
            device->play(source->spec().frames_per(samples));
        }
    }
};

void open_tone(app::PlaybackService& playback)
{
    static_cast<void>(playback.open({
        media::ResourceReference{"tone", "controlled", "Tone"}
    }));
    ASSERT_TRUE(await_gui([&] {
        playback.pump();
        return playback.loaded();
    }));
    ASSERT_EQ(playback.play(), engine::CommandResult::accepted);
}

class EqualizerUi : public wiola::testing::GuiInteraction {
protected:
    template<typename Widget>
    Widget* find(QWidget& owner, const char* name)
    {
        auto* result = owner.findChild<Widget*>(name);
        EXPECT_NE(result, nullptr) << name;
        return result;
    }

    ManualDevice device;
    app::PlaybackService playback{device.factory(), tones()};
    QSettings settings{data_.filePath("eq.ini"), QSettings::IniFormat};
    platform::qt::QtSettingsAdapter writer{settings};
    app::EqualizerPresets presets{writer, 12};
    app::EqualizerControl control{playback, writer, &presets};
    wiola::testing::PlayerControls commands{playback, writer, control};
    platform::qt::QtSoundToolsStore filter_store{settings};
    app::SoundToolsControl filters{playback.sound_tools(), filter_store};
};

TEST_F(EqualizerUi, NumericEditingAddsRemovesAndPersistsEveryFilterType)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto* list = find<QListWidget>(panel, "equalizerBands");
    auto* frequency = find<QDoubleSpinBox>(panel, "equalizerBandFrequency");
    auto* gain = find<QDoubleSpinBox>(panel, "equalizerBandGain");
    auto* quality = find<QDoubleSpinBox>(panel, "equalizerBandQuality");
    auto* type = find<QComboBox>(panel, "equalizerBandType");
    auto* enabled = find<QCheckBox>(panel, "equalizerBandEnabled");
    auto* add = find<QPushButton>(panel, "equalizerAddBand");
    auto* remove = find<QPushButton>(panel, "equalizerRemoveBand");
    const auto original = control.program().count;
    add->click();
    ASSERT_EQ(control.program().count, original + 1);
    EXPECT_EQ(list->currentRow(), static_cast<int>(original));
    const auto id = control.program().bands[original].id;
    frequency->setValue(750.0);
    gain->setValue(-4.5);
    quality->setValue(2.25);
    EXPECT_EQ(control.program().bands[original].id, id);
    EXPECT_DOUBLE_EQ(control.program().bands[original].frequency.hz(), 750.0);
    EXPECT_FLOAT_EQ(control.program().bands[original].gain_db, -4.5F);
    EXPECT_DOUBLE_EQ(control.program().bands[original].quality, 2.25);

    for (int index = 0; index < type->count(); ++index) {
        type->setCurrentIndex(index);
        const auto band = control.program().bands[original];
        EXPECT_EQ(static_cast<int>(band.kind), type->currentData().toInt());
        EXPECT_EQ(gain->isEnabled(), band.uses_gain());
    }
    enabled->setChecked(false);
    EXPECT_FALSE(control.program().bands[original].enabled);
    EXPECT_EQ(*writer.read({}, playback.equalizer_config()).equalizer_program, control.program());
    remove->click();
    EXPECT_EQ(control.program().count, original);
    list->setCurrentRow(0);
    panel.activateWindow();
    list->setFocus();
    ASSERT_TRUE(await_gui([&] { return list->hasFocus(); }));
    QTest::keyClick(list, Qt::Key_Delete);
    EXPECT_EQ(control.program().count, original - 1);
}

TEST_F(EqualizerUi, GraphSelectionDoesNotEditAndDraggingChangesTheSelectedBand)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    const auto id = control.program().bands[4].id;
    const auto original = control.program();
    const auto start = graph->band_position(id).toPoint();
    QTest::mouseClick(graph, Qt::LeftButton, Qt::NoModifier, start);
    EXPECT_EQ(control.program(), original);
    EXPECT_EQ(graph->selected_band(), id);
    const auto area = graph->plot_area();
    const auto target = QPointF{area.center().x(), area.top() + area.height() / 3.0}.toPoint();
    QTest::mousePress(graph, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(graph, target);
    QTest::mouseRelease(graph, Qt::LeftButton, Qt::NoModifier, target);
    const auto edited = control.program().bands[4];
    EXPECT_NEAR(edited.frequency.hz(), graph->frequency_at(target.x()), 1e-8);
    EXPECT_NEAR(edited.gain_db, graph->gain_at(target.y()), 1e-5);
    EXPECT_EQ(edited.id, id);
    EXPECT_DOUBLE_EQ(edited.quality, original.bands[4].quality);
    QTest::keyClick(graph, Qt::Key_Right);
    EXPECT_GT(control.program().bands[4].frequency, edited.frequency);
    QTest::keyClick(graph, Qt::Key_Left);
    QTest::keyClick(graph, Qt::Key_Up);
    QTest::keyClick(graph, Qt::Key_Down);
    QTest::keyClick(graph, Qt::Key_Escape);
    QWheelEvent wheel{
        QPointF{target},
        graph->mapToGlobal(target), {},
        {0, 120},
        Qt::NoButton, Qt::NoModifier,
        Qt::NoScrollPhase, false
    };
    QCoreApplication::sendEvent(graph, &wheel);
    EXPECT_GT(control.program().bands[4].quality, original.bands[4].quality);
    QTest::keyClick(graph, Qt::Key_Delete);
    EXPECT_EQ(control.program().count, original.count - 1);
}

TEST_F(EqualizerUi, DoubleClickAddsABandAndEmptyProgramsRemainEditable)
{
    ASSERT_TRUE(control.apply_program({}));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    auto* editor = find<EqualizerBandEditor>(panel, "equalizerBandEditor");
    EXPECT_FALSE(editor->isEnabled());
    QTest::keyClick(graph, Qt::Key_Right);
    QWheelEvent wheel{
        QPointF{graph->rect().center()},
        graph->mapToGlobal(graph->rect().center()), {},
        {0, 120},
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false
    };
    QCoreApplication::sendEvent(graph, &wheel);
    const auto where = graph->plot_area().center().toPoint();
    QTest::mouseMove(graph, where);
    QTest::mouseClick(graph, Qt::RightButton, Qt::NoModifier, where);
    QTest::mouseDClick(graph, Qt::RightButton, Qt::NoModifier, where);
    EXPECT_EQ(control.program().count, 0U);
    QTest::mouseDClick(graph, Qt::LeftButton, Qt::NoModifier, where);
    ASSERT_EQ(control.program().count, 1U);
    EXPECT_TRUE(editor->isEnabled());
    EXPECT_NEAR(control.program().bands[0].frequency.hz(), graph->frequency_at(where.x()), 1e-8);
    const auto id = control.program().bands[0].id;
    graph->remove_requested(9999);
    graph->band_edited({.id = {9999}});
    EXPECT_EQ(control.program().count, 1U);
    graph->select_band({9999});
    EXPECT_EQ(graph->selected_band().value, 0U);
    EXPECT_EQ(graph->band_position({9999}), QPointF{});
    graph->select_band(id);
    QTest::keyClick(graph, Qt::Key_Delete);
    EXPECT_EQ(control.program().count, 0U);
}

TEST_F(EqualizerUi, BandCapacityIsReportedAndARejectedEditRestoresAcceptedValues)
{
    auto program = control.program();
    program.count = audio::EqualizerProgram::capacity;
    for (std::size_t index = 0; index < program.count; ++index)
        program.bands[index] = {.id = {index + 1},
            .frequency = units::Frequency{1000.0 + index * 10.0}};
    ASSERT_TRUE(control.apply_program(program));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    EXPECT_FALSE(find<QPushButton>(panel, "equalizerAddBand")->isEnabled());
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    QTest::mouseDClick(graph, Qt::LeftButton, Qt::NoModifier,
        graph->plot_area().center().toPoint());
    EXPECT_EQ(control.program().count, audio::EqualizerProgram::capacity);
    playback.stop_accepting();
    find<QDoubleSpinBox>(panel, "equalizerBandGain")->setValue(2.0);
    EXPECT_EQ(control.program(), program);
    EXPECT_DOUBLE_EQ(find<QDoubleSpinBox>(panel, "equalizerBandGain")->value(), 0.0);
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Could not apply"));
    auto* spectrum = find<QCheckBox>(panel, "equalizerSpectrumEnabled");
    spectrum->setChecked(false);
    spectrum->setChecked(true);
    EXPECT_FALSE(spectrum->isChecked());
    EXPECT_FALSE(find<QCheckBox>(panel, "equalizerSpectrumFreeze")->isEnabled());
}

TEST_F(EqualizerUi, InactiveBandsKeepTheirFrequencyAndFollowStreamChanges)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto program = control.program();
    program.count = 1;
    program.bands[0].frequency = units::Frequency{100000.0};
    ASSERT_TRUE(control.apply_program(program));
    ASSERT_TRUE(await_gui([&] {
        return find<QDoubleSpinBox>(panel, "equalizerBandFrequency")->value() == 100000.0;
    }));
    EXPECT_TRUE(find<QLabel>(panel, "equalizerBandNotice")->isVisible());
    EXPECT_EQ(control.program(), program);
    find<QCheckBox>(panel, "equalizerEnabled")->setChecked(false);
    EXPECT_TRUE(find<QLabel>(panel, "equalizerPreamp")->text().contains("bypassed"));
}

TEST_F(EqualizerUi, LiveSpectrumCanFreezeResumeExpireAndUnsubscribeWithoutChangingPlayback)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    open_tone(playback);
    auto* status = find<QLabel>(panel, "equalizerStatus");
    ASSERT_TRUE(await_gui([&] {
        device.advance();
        return status->text().contains("Before EQ");
    }));
    auto* freeze = find<QCheckBox>(panel, "equalizerSpectrumFreeze");
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    freeze->setChecked(true);
    QCoreApplication::processEvents();
    const auto frozen = graph->grab().toImage();
    const auto first = control.spectrum();
    ASSERT_TRUE(first);
    ASSERT_TRUE(await_gui([&] {
        device.advance();
        const auto current = control.spectrum();
        return current && current->revision != first->revision;
    }));
    EXPECT_EQ(graph->size(), frozen.size());
    EXPECT_EQ(graph->grab().toImage(), frozen);
    EXPECT_TRUE(playback.playing());
    freeze->setChecked(false);
    ASSERT_TRUE(await_gui([&] { return status->text().contains("Before EQ"); }));
    ASSERT_TRUE(await_gui([&] { return status->text().contains("Waiting for audio"); }));
    auto* enabled = find<QCheckBox>(panel, "equalizerSpectrumEnabled");
    enabled->setChecked(false);
    EXPECT_FALSE(control.spectrum());
    enabled->setChecked(true);
    panel.hide();
    EXPECT_FALSE(control.spectrum());
    EXPECT_TRUE(playback.playing());
}

TEST_F(EqualizerUi, ClearingSpectrumAlsoClearsFreezeAndCanResumeFreshMeasurements)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    open_tone(playback);
    auto* status = find<QLabel>(panel, "equalizerStatus");
    auto* live = find<QCheckBox>(panel, "equalizerSpectrumEnabled");
    auto* freeze = find<QCheckBox>(panel, "equalizerSpectrumFreeze");

    ASSERT_TRUE(await_gui([&] {
        device.advance();
        return status->text().contains("Before EQ");
    }));
    freeze->setChecked(true);
    EXPECT_TRUE(status->text().contains("frozen"));

    live->setChecked(false);
    EXPECT_FALSE(freeze->isChecked());
    EXPECT_FALSE(freeze->isEnabled());
    EXPECT_FALSE(status->text().contains("frozen"));
    EXPECT_FALSE(control.spectrum());

    live->setChecked(true);
    EXPECT_FALSE(freeze->isChecked());
    EXPECT_TRUE(freeze->isEnabled());
    ASSERT_TRUE(await_gui([&] {
        device.advance();
        return status->text().contains("Before EQ");
    }));
}

TEST_F(EqualizerUi, LowRateSpectrumWaitsForItsHopCadenceBeforeExpiring)
{
    ManualDevice output;
    app::PlaybackService low{output.factory(),
        tones({.sample_rate = units::Frequency{8000}, .num_channels = 2})};
    QSettings stored{data_.filePath("low-rate.ini"), QSettings::IniFormat};
    platform::qt::QtSettingsAdapter storage{stored};
    app::EqualizerControl equalizer{low, storage};
    open_tone(low);
    wiola::testing::PlayerControls client{low, storage, equalizer};
    EqualizerPanel panel{equalizer, client.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto* status = find<QLabel>(panel, "equalizerStatus");

    ASSERT_TRUE(await_gui([&] {
        output.advance();
        return status->text().contains("Before EQ");
    }));
    const auto previous = equalizer.spectrum();
    ASSERT_TRUE(previous);

    // One 8 kHz hop takes 256 ms, before worker and GUI scheduling. The old 250 ms
    // deadline expired during this ordinary arrival allowance; no new audio is needed here.
    QTest::qWait(350);
    EXPECT_TRUE(status->text().contains("Before EQ"));

    output.advance(audio::SpectrumFeed::hop_frames);
    ASSERT_TRUE(await_gui([&] {
        const auto latest = equalizer.spectrum();
        return latest && latest->revision != previous->revision &&
            status->text().contains("Before EQ");
    }));

    ASSERT_TRUE(await_gui([&] { return status->text().contains("Waiting for audio"); }));
}

TEST_F(EqualizerUi, SpectrumBackendFailureIsVisibleAndCanBeDisabled)
{
    ManualDevice failing_device;
    app::PlaybackService failing{failing_device.factory(), tones(),
        [](pcm::StreamSpec, std::span<const float>) -> audio::Spectrum {
            throw std::runtime_error{"controlled spectrum failure"};
        }};
    app::EqualizerControl failing_control{failing, writer};
    wiola::testing::PlayerControls client{failing, writer, failing_control};
    EqualizerPanel panel{failing_control, client.player.handle(), nullptr};
    watch(panel);
    panel.show();
    open_tone(failing);
    ASSERT_TRUE(await_gui([&] {
        failing_device.advance();
        return find<QLabel>(panel, "equalizerStatus")->text().contains("unavailable");
    }));
    EXPECT_TRUE(failing.playing());
    find<QCheckBox>(panel, "equalizerSpectrumEnabled")->setChecked(false);
    EXPECT_FALSE(failing_control.spectrum());
}

TEST_F(EqualizerUi, PreciseEditorPreservesUneditedValuesAndHandlesUnsupportedTypes)
{
    EqualizerBandEditor editor;
    watch(editor);
    editor.show();
    std::vector<audio::EqualizerBand> changes;
    QObject::connect(&editor, &EqualizerBandEditor::band_edited, [&](auto band) {
        changes.push_back(band);
        editor.set_band(band, 12.0F, true, 20000.0);
    });
    auto* gain = find<QDoubleSpinBox>(editor, "equalizerBandGain");
    gain->setValue(2.0);
    EXPECT_TRUE(changes.empty());
    audio::EqualizerBand original{.id = {44},
        .frequency = units::Frequency{1000.123456},
        .gain_db = 1.25F,
        .quality = std::sqrt(0.5)};
    editor.set_band(original, 12.0F, true, 20000.0);
    gain->setValue(3.0);
    ASSERT_EQ(changes.size(), 1U);
    EXPECT_EQ(changes.back().frequency, original.frequency);
    EXPECT_DOUBLE_EQ(changes.back().quality, original.quality);
    original.kind = static_cast<audio::FilterKind>(999);
    editor.set_band(original, 12.0F, false, 20000.0);
    gain->setValue(4.0);
    EXPECT_EQ(changes.size(), 1U);
    EXPECT_FALSE(EqualizerBandEditor::filter_name(original.kind).isEmpty());
}

TEST_F(EqualizerUi, GraphPaintsBothScalesUsingTheCurrentPaletteAndCancelsLostDrags)
{
    EqualizerGraph graph;
    watch(graph);
    graph.resize(graph.sizeHint());
    auto program = control.program();
    std::array<bool, audio::EqualizerProgram::capacity> active{};
    active.fill(true);
    graph.set_program(program, active, control.max_band_gain());
    graph.select_band(program.bands[0].id);
    graph.set_response({
        {20.0,    0.0                                     },
        {1000.0,  -3.0                                    },
        {2000.0,  std::numeric_limits<double>::quiet_NaN()},
        {20000.0, 0.0                                     }
    });
    auto empty = std::make_shared<audio::Spectrum>();
    empty->bins = {
        {units::Frequency{}, 0.0}
    };
    auto spectrum = std::make_shared<audio::Spectrum>();
    spectrum->bins = {
        {units::Frequency{10.0},    1.0  },
        {units::Frequency{100.0},   0.1  },
        {units::Frequency{1000.0},  0.01 },
        {units::Frequency{20000.0}, 0.001},
        {units::Frequency{24000.0}, 0.0  }
    };
    graph.show();
    graph.set_spectrum(empty, {});
    EXPECT_FALSE(graph.grab().isNull());
    graph.set_spectrum(spectrum, spectrum);
    for (const auto theme : {Theme::light, Theme::dark, Theme::midnight, Theme::studio}) {
        apply_theme(theme);
        graph.setFocus();
        EXPECT_FALSE(graph.grab().isNull());
        EXPECT_EQ(graph.grab().toImage().pixelColor(0, 0), graph.palette().color(QPalette::Base));
    }
    graph.setLayoutDirection(Qt::RightToLeft);
    EXPECT_LT(graph.band_position(program.bands[0].id).x(),
        graph.band_position(program.bands[9].id).x());
    std::size_t edits{0};
    QObject::connect(&graph, &EqualizerGraph::band_edited, [&](auto) { ++edits; });
    const auto point = graph.band_position(program.bands[0].id).toPoint();
    QTest::mousePress(&graph, Qt::LeftButton, Qt::NoModifier, point);
    QEvent lost{QEvent::UngrabMouse};
    QCoreApplication::sendEvent(&graph, &lost);
    QTest::mouseMove(&graph, graph.plot_area().center().toPoint());
    QTest::mouseRelease(&graph, Qt::LeftButton, Qt::NoModifier, point);
    EXPECT_EQ(edits, 0U);
    program.bands[0].kind = audio::FilterKind::high_pass;
    graph.set_program(program, active, control.max_band_gain());
    QTest::keyClick(&graph, Qt::Key_Up);
    QTest::keyClick(&graph, Qt::Key_Down);
    QTest::mouseDClick(&graph, Qt::LeftButton, Qt::NoModifier,
        graph.band_position(program.bands[0].id).toPoint());
    EXPECT_GE(edits, 2U);
    program.count = audio::EqualizerProgram::capacity + 1;
    graph.set_program(program, active, control.max_band_gain());
}

TEST_F(EqualizerUi, LanguageChangesKeepSelectionParameterPrecisionAndNumericDrafts)
{
    QSettings language_settings{data_.filePath("language.ini"), QSettings::IniFormat};
    Localization language{language_settings, {"en"}};
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto* list = find<QListWidget>(panel, "equalizerBands");
    list->setCurrentRow(4);
    auto* frequency = find<QDoubleSpinBox>(panel, "equalizerBandFrequency");
    auto* input = frequency->findChild<QLineEdit*>();
    ASSERT_NE(input, nullptr);
    input->setText("User draft");
    const auto original = control.program();
    const auto selection = list->currentItem()->data(Qt::UserRole);
    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(input->text(), "User draft");
    EXPECT_EQ(control.program(), original);
    EXPECT_EQ(list->currentItem()->data(Qt::UserRole), selection);
    EXPECT_EQ(language.select("en"), LanguageError::none);
}

TEST_F(EqualizerUi, LargeFontsKeepPlotLabelsAndBandCommandsAccessibleByScrolling)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    auto large = panel.font();
    large.setPointSize(24);
    panel.setFont(large);
    panel.resize(500, 350);
    panel.show();
    ASSERT_TRUE(await_gui([&] { return panel.isVisible(); }));
    QCoreApplication::processEvents();

    auto* viewport = find<QScrollArea>(panel, "equalizerWindowScroll");
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    auto* add = find<QPushButton>(panel, "equalizerAddBand");
    auto* remove = find<QPushButton>(panel, "equalizerRemoveBand");
    EXPECT_GT(viewport->verticalScrollBar()->maximum(), 0);
    EXPECT_GE(graph->plot_area().height(), graph->fontMetrics().height() * 8);
    EXPECT_GE(add->height(), add->sizeHint().height());
    EXPECT_GE(remove->height(), remove->sizeHint().height());

    viewport->ensureWidgetVisible(add);
    const auto original = control.num_bands();
    QTest::mouseClick(add, Qt::LeftButton);
    EXPECT_EQ(control.num_bands(), original + 1);
    viewport->ensureWidgetVisible(remove);
    QTest::mouseClick(remove, Qt::LeftButton);
    EXPECT_EQ(control.num_bands(), original);
}

TEST_F(EqualizerUi, ANewSampleRateRefreshesActivityWithoutDiscardingAuthoredBands)
{
    auto format = std::make_shared<pcm::StreamSpec>();
    auto provider =
        wiola::testing::FakeMediaProvider::decoder_only([format](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<ToneDecoder>(*format)};
        });
    ManualDevice changed_device;
    app::PlaybackService changed{changed_device.factory(), provider};
    app::EqualizerControl changed_control{changed, writer};
    auto program = changed_control.program();
    program.count = 1;
    program.bands[0].frequency = units::Frequency{16000.0};
    program.bands[0].gain_db = 3.0F;
    ASSERT_TRUE(changed_control.apply_program(program));
    wiola::testing::PlayerControls client{changed, writer, changed_control};
    EqualizerPanel panel{changed_control, client.player.handle(), nullptr};
    watch(panel);
    panel.show();
    open_tone(changed);
    format->sample_rate = units::Frequency{8000.0};
    static_cast<void>(changed.open({
        media::ResourceReference{"tone", "narrow", "Narrow"}
    }));
    ASSERT_TRUE(await_gui([&] {
        changed.pump();
        return changed_control.stream_spec().sample_rate == format->sample_rate &&
            find<QLabel>(panel, "equalizerBandNotice")->isVisible();
    }));
    EXPECT_EQ(changed_control.program(), program);
    EXPECT_DOUBLE_EQ(find<QDoubleSpinBox>(panel, "equalizerBandFrequency")->value(), 16000.0);
    format->sample_rate = units::Frequency{48000.0};
    static_cast<void>(changed.open({
        media::ResourceReference{"tone", "wide", "Wide"}
    }));
    ASSERT_TRUE(await_gui([&] {
        changed.pump();
        return changed_control.stream_spec().sample_rate == format->sample_rate &&
            !find<QLabel>(panel, "equalizerBandNotice")->isVisible();
    }));
    EXPECT_EQ(changed_control.program(), program);
}

} // namespace

int main(int argc, char** argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    return wiola::testing::run_gui_tests(argc, argv);
}

TEST_F(EqualizerUi, ResetUndoAndComparisonControlsRecoverTheSound)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    control.set_band_gain(0, 3);
    ASSERT_TRUE(await_gui([&] { return find<QPushButton>(panel, "equalizerUndo")->isEnabled(); }));
    find<QPushButton>(panel, "equalizerCompareB")->click();
    EXPECT_FLOAT_EQ(control.band_gain(0), 0);
    control.set_band_gain(0, -4);
    find<QPushButton>(panel, "equalizerCopyComparison")->click();
    find<QPushButton>(panel, "equalizerCompareA")->click();
    EXPECT_FLOAT_EQ(control.band_gain(0), -4);
    find<QPushButton>(panel, "equalizerReset")->click();
    EXPECT_FLOAT_EQ(control.band_gain(0), 0);
    EXPECT_FALSE(control.independent());
    find<QPushButton>(panel, "equalizerUndo")->click();
    EXPECT_FLOAT_EQ(control.band_gain(0), -4);
    find<QPushButton>(panel, "equalizerRedo")->click();
    EXPECT_FLOAT_EQ(control.band_gain(0), 0);
    EXPECT_TRUE(find<QPushButton>(panel, "equalizerReset")->toolTip().contains("Undo"));
}

TEST_F(EqualizerUi, AdvancedChannelViewEditsOnlyItsSelectedSpeaker)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* separate = find<QCheckBox>(panel, "equalizerSeparateChannels");
    auto* channel = find<QComboBox>(panel, "equalizerChannel");
    ASSERT_TRUE(channel->isVisible());
    EXPECT_FALSE(channel->isEnabled());
    separate->click();
    ASSERT_TRUE(control.independent());
    ASSERT_EQ(channel->count(), 2);
    channel->setCurrentIndex(1);
    ASSERT_TRUE(QMetaObject::invokeMethod(channel, "activated", Q_ARG(int, 1)));
    EXPECT_EQ(control.channel(), 1U);
    control.set_band_gain(0, 4);
    channel->setCurrentIndex(0);
    ASSERT_TRUE(QMetaObject::invokeMethod(channel, "activated", Q_ARG(int, 0)));
    EXPECT_FLOAT_EQ(control.band_gain(0), 0);
    separate->click();
    EXPECT_FALSE(control.independent());
    separate->click();
    channel->setCurrentIndex(1);
    ASSERT_TRUE(QMetaObject::invokeMethod(channel, "activated", Q_ARG(int, 1)));
    EXPECT_FLOAT_EQ(control.band_gain(0), 4);
}

TEST_F(EqualizerUi, OneGraphDragIsOneUndoStep)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    const auto id = control.program().bands[2].id;
    const auto origin = graph->band_position(id).toPoint();
    QTest::mousePress(graph, Qt::LeftButton, Qt::NoModifier, origin);
    QTest::mouseMove(graph, origin + QPoint{10, -10});
    QTest::mouseMove(graph, origin + QPoint{20, -20});
    QTest::mouseRelease(graph, Qt::LeftButton, Qt::NoModifier, origin + QPoint{20, -20});
    ASSERT_TRUE(control.can_undo());
    find<QPushButton>(panel, "equalizerUndo")->click();
    EXPECT_FALSE(control.can_undo());
    EXPECT_FLOAT_EQ(control.program().bands[2].gain_db, 0);
}

TEST_F(EqualizerUi, DetectedLayoutsShowHonestSpeakerNamesAndKeepResetAvailable)
{
    const std::array formats{
        pcm::StreamSpec{.num_channels = 1, .channel_layout = pcm::ChannelLayout::mono},
        pcm::StreamSpec{.num_channels = 6,
                        .channel_layout = pcm::ChannelLayout::five_point_one_side},
        pcm::StreamSpec{.num_channels = 6,
                        .channel_layout = pcm::ChannelLayout::five_point_one_back},
        pcm::StreamSpec{.num_channels = 4},
    };
    for (const auto spec : formats) {
        ManualDevice output;
        app::PlaybackService service{output.factory(), tones(spec)};
        app::EqualizerControl editing{service, writer};
        wiola::testing::PlayerControls client{service, writer, editing};
        EqualizerPanel panel{editing, client.player.handle(), nullptr};
        panel.show();
        open_tone(service);
        ASSERT_TRUE(await_gui([&] {
            return panel.findChild<QComboBox*>("equalizerChannel")->count() ==
                static_cast<int>(spec.num_channels);
        }));
        auto* channel = find<QComboBox>(panel, "equalizerChannel");
        EXPECT_EQ(channel->itemText(0),
            spec.num_channels == 1       ? "Mono"
                : spec.num_channels == 4 ? "Channel 1"
                                         : "Front left");
        if (spec.num_channels == 6) {
            EXPECT_EQ(channel->itemText(2), "Front center");
            EXPECT_EQ(channel->itemText(3), "Subwoofer (LFE)");
            EXPECT_EQ(channel->itemText(4),
                spec.channel_layout == pcm::ChannelLayout::five_point_one_side ? "Side left"
                                                                               : "Rear left");
            EXPECT_EQ(channel->itemText(5),
                spec.channel_layout == pcm::ChannelLayout::five_point_one_side ? "Side right"
                                                                               : "Rear right");
        }
        service.stop_accepting();
        find<QPushButton>(panel, "equalizerReset")->click();
        EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("previous sound"));
    }
}

TEST_F(EqualizerUi, SavingFailuresLeaveAudibleEditsRecoverable)
{
    class UnavailableSettings final : public app::PlaybackSettingsWriter {
    public:
        void write_volume_position(int) override { throw std::runtime_error{"unavailable"}; }

        void write_boosted(bool) override { throw std::runtime_error{"unavailable"}; }

        void write_equalizer_program(const audio::EqualizerProgram&) override
        {
            throw std::runtime_error{"unavailable"};
        }

        void write_equalizer_settings(const audio::EqualizerSettings&) override
        {
            throw std::runtime_error{"unavailable"};
        }
    } unavailable;

    app::EqualizerControl editing{playback, unavailable, &presets};
    wiola::testing::PlayerControls client{playback, unavailable, editing};
    EqualizerPanel panel{editing, client.player.handle(), nullptr};
    panel.show();
    find<QPushButton>(panel, "equalizerCompareB")->click();
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Undo"));
    find<QCheckBox>(panel, "equalizerEnabled")->setChecked(false);
    EXPECT_FALSE(editing.enabled());
    EXPECT_TRUE(find<QPushButton>(panel, "equalizerUndo")->isEnabled());
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Undo"));
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    const auto origin = graph->band_position(editing.program().bands[2].id).toPoint();
    QTest::mousePress(graph, Qt::LeftButton, Qt::NoModifier, origin);
    QTest::mouseMove(graph, origin + QPoint{15, -15});
    QTest::mouseRelease(graph, Qt::LeftButton, Qt::NoModifier, origin + QPoint{15, -15});
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Undo"));
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    choice->setCurrentIndex(1);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 1)));
    EXPECT_EQ(editing.program().count, 0);
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Undo"));

    DjPanel dj{editing, filters, nullptr};
    find<QSlider>(dj, "djBass")->setValue(25);
    EXPECT_FLOAT_EQ(editing.program().tones.bass, 2.5F);
    EXPECT_TRUE(find<QLabel>(dj, "djStatus")->text().contains("Undo"));
}

TEST_F(EqualizerUi, GenrePickerIsOptInUndoableAndKeepsToneChannelsAndListeningOptions)
{
    auto route = control.program();
    route.tones.bass = 1.5F;
    ASSERT_TRUE(control.apply_program(route));
    ASSERT_TRUE(control.set_independent(true));
    control.select_channel(1);
    control.set_enabled(false);
    ASSERT_TRUE(control.set_options(false, false));
    const auto initial = control.workspace();
    const auto other_channel = playback.equalizer_program();
    const auto initial_filters = filters.settings();
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* picker = find<QComboBox>(panel, "equalizerPresets");
    EXPECT_EQ(control.workspace(), initial);
    EXPECT_TRUE(presets.values().empty());

    for (const auto* title : {"Pop", "Rock", "Metal", "Hip-hop", "Electronic", "Dance", "Jazz",
             "Classical", "Acoustic", "R&B / Soul", "Reggae", "Ambient"}) {
        const auto index = picker->findText(title);
        ASSERT_GE(index, 2) << title;
        const auto before = control.workspace();
        const auto previous_route = control.program();
        picker->setCurrentIndex(index);
        ASSERT_TRUE(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, index)));
        EXPECT_EQ(control.program().count, app::GenreEqualizerPreset::band_count) << title;
        EXPECT_EQ(control.program().tones, route.tones) << title;
        EXPECT_FALSE(control.enabled()) << title;
        EXPECT_TRUE(control.independent()) << title;
        EXPECT_EQ(control.channel(), 1U) << title;
        EXPECT_EQ(control.workspace().preserve_volume, before.preserve_volume);
        EXPECT_EQ(control.workspace().match_loudness, before.match_loudness);
        EXPECT_EQ(picker->currentText(), title);
        EXPECT_FALSE(find<QPushButton>(panel, "equalizerDeletePreset")->isEnabled());
        EXPECT_FALSE(find<QPushButton>(panel, "equalizerRenamePreset")->isEnabled());

        ASSERT_TRUE(control.undo());
        EXPECT_EQ(control.program(), previous_route);
        ASSERT_TRUE(control.redo());
        EXPECT_EQ(control.program().count, app::GenreEqualizerPreset::band_count);
    }
    for (const auto& band : other_channel.view()) {
        if (band.channel == 0) {
            const auto full = playback.equalizer_program();
            EXPECT_NE(std::ranges::find(full.view(), band), full.view().end());
        }
    }
    const auto current_mode = static_cast<std::size_t>(control.mode());
    for (std::size_t mode = 0; mode < initial.modes.size(); ++mode) {
        if (mode != current_mode)
            EXPECT_EQ(control.workspace().modes[mode], initial.modes[mode]);
    }
    EXPECT_EQ(filters.settings(), initial_filters);
    EXPECT_TRUE(presets.values().empty());
}

TEST_F(EqualizerUi, GenreNamesTranslateAndUserCopiesRemainIndependentlyEditable)
{
    Localization language{settings, {"en"}};
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* picker = find<QComboBox>(panel, "equalizerPresets");
    picker->setCurrentIndex(picker->findText("Rock"));
    ASSERT_TRUE(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, picker->currentIndex())));
    auto* name = find<QLineEdit>(panel, "equalizerPresetName");
    name->setText("Rock");
    find<QPushButton>(panel, "equalizerSavePreset")->click();
    ASSERT_NE(presets.find("Rock"), nullptr);
    EXPECT_EQ(picker->currentData().toString(), "Rock");
    EXPECT_TRUE(find<QPushButton>(panel, "equalizerRenamePreset")->isEnabled());

    const auto before = control.workspace();
    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(control.workspace(), before);
    EXPECT_GE(picker->findText(QString::fromUtf8("Рок")), 2);
    EXPECT_GE(picker->findText(QString::fromUtf8("Классика")), 2);
    EXPECT_EQ(picker->currentData().toString(), "Rock");
    find<QPushButton>(panel, "equalizerDeletePreset")->click();
    EXPECT_TRUE(presets.values().empty());
    EXPECT_GE(picker->findText(QString::fromUtf8("Рок")), 2);
    EXPECT_EQ(control.workspace(), before);
}

TEST_F(EqualizerUi, SavedPresetManagerReordersRenamesAndDeletesWithoutLoadingTheSound)
{
    for (const auto* name : {"A", "B", "C"})
        ASSERT_TRUE(presets.save({.name = name,
            .program = std::make_shared<const audio::EqualizerProgram>(control.program())}));
    const auto before = control.workspace();
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    find<QPushButton>(panel, "equalizerManagePresets")->click();
    auto* list = find<QListWidget>(panel, "equalizerSavedPresetList");
    auto* picker = find<QComboBox>(panel, "equalizerPresets");
    ASSERT_TRUE(list->isVisible());
    ASSERT_EQ(list->count(), 3);
    list->setCurrentRow(1);
    find<QPushButton>(panel, "equalizerMovePresetUp")->click();
    EXPECT_EQ(presets.values()[0].name, "B");
    EXPECT_LT(picker->findData("B"), picker->findData("A"));
    find<QPushButton>(panel, "equalizerMovePresetDown")->click();
    EXPECT_EQ(presets.values()[0].name, "A");
    EXPECT_EQ(list->currentItem()->text(), "B");

    ASSERT_TRUE(list->model()->moveRow({}, 0, {}, 3));
    ASSERT_TRUE(await_gui([&] { return presets.values().back().name == "A"; }));
    app::EqualizerPresets restored{writer, 12};
    EXPECT_EQ(restored.values()[0].name, "B");
    EXPECT_EQ(restored.values()[1].name, "C");
    EXPECT_EQ(restored.values()[2].name, "A");
    list->setCurrentRow(0);
    find<QLineEdit>(panel, "equalizerPresetName")->setText("Bee");
    find<QPushButton>(panel, "equalizerRenamePreset")->click();
    EXPECT_EQ(presets.values()[0].name, "Bee");
    find<QPushButton>(panel, "equalizerDeletePreset")->click();
    EXPECT_EQ(presets.values()[0].name, "C");
    EXPECT_EQ(control.workspace(), before);
}

TEST_F(EqualizerUi, PickerContextActionsManageSavedEntriesButNeverBuiltInCurves)
{
    for (const auto* name : {"A", "B"})
        ASSERT_TRUE(presets.save({.name = name,
            .program = std::make_shared<const audio::EqualizerProgram>(control.program())}));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* picker = find<QComboBox>(panel, "equalizerPresets");
    const auto before = control.workspace();
    const auto open_menu = [&](int row) {
        picker->showPopup();
        const auto index = picker->model()->index(row, 0);
        picker->view()->scrollTo(index);
        QCoreApplication::processEvents();
        auto* viewport = picker->view()->viewport();
        const auto point = picker->view()->visualRect(index).center();
        QContextMenuEvent request{QContextMenuEvent::Mouse, point, viewport->mapToGlobal(point)};
        QCoreApplication::sendEvent(viewport, &request);
    };
    open_menu(picker->findData("B"));
    ASSERT_TRUE(await_gui([&] {
        return panel.findChild<QMenu*>("equalizerPresetMenu") != nullptr;
    }));
    auto* menu = panel.findChild<QMenu*>("equalizerPresetMenu");
    auto* up = menu->findChild<QAction*>("presetMoveUp");
    ASSERT_NE(up, nullptr);
    up->trigger();
    menu->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    EXPECT_EQ(presets.values()[0].name, "B");

    open_menu(picker->findData("B"));
    ASSERT_TRUE(await_gui([&] {
        return panel.findChild<QMenu*>("equalizerPresetMenu") != nullptr;
    }));
    menu = panel.findChild<QMenu*>("equalizerPresetMenu");
    menu->findChild<QAction*>("presetMoveDown")->trigger();
    menu->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    EXPECT_EQ(presets.values()[0].name, "A");

    open_menu(picker->findData("A"));
    ASSERT_TRUE(await_gui([&] {
        return panel.findChild<QMenu*>("equalizerPresetMenu") != nullptr;
    }));
    menu = panel.findChild<QMenu*>("equalizerPresetMenu");
    menu->findChild<QAction*>("presetRemove")->trigger();
    menu->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    EXPECT_EQ(presets.find("A"), nullptr);
    open_menu(picker->findText("Rock"));
    EXPECT_EQ(panel.findChild<QMenu*>("equalizerPresetMenu"), nullptr);
    picker->hidePopup();
    EXPECT_EQ(control.workspace(), before);
}

TEST_F(EqualizerUi, PresetPickerSavesCopiesRenamesLoadsAndDeletesWithoutTouchingOtherSounds)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    auto* name = find<QLineEdit>(panel, "equalizerPresetName");
    auto* save = find<QPushButton>(panel, "equalizerSavePreset");
    EXPECT_FALSE(name->isVisible());
    control.set_band_gain(0, 3);
    find<QPushButton>(panel, "equalizerSavePresetAs")->click();
    ASSERT_TRUE(name->isVisible());
    name->setText("My sound");
    save->click();
    ASSERT_NE(presets.find("My sound"), nullptr);
    EXPECT_EQ(choice->currentData().toString(), "My sound");
    name->setText("Copy");
    save->click();
    ASSERT_EQ(presets.values().size(), 2U);
    name->setText("Renamed");
    find<QPushButton>(panel, "equalizerRenamePreset")->click();
    ASSERT_NE(presets.find("Renamed"), nullptr);
    choice->setCurrentIndex(1);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 1)));
    EXPECT_EQ(control.program().count, 0U);
    const auto index = choice->findData("My sound");
    ASSERT_GE(index, 2);
    choice->setCurrentIndex(index);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, index)));
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
    find<QPushButton>(panel, "equalizerReset")->click();
    EXPECT_EQ(presets.values().size(), 2U);
    choice->setCurrentIndex(choice->findData("Renamed"));
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, choice->currentIndex())));
    find<QPushButton>(panel, "equalizerDeletePreset")->click();
    EXPECT_EQ(presets.find("Renamed"), nullptr);
    EXPECT_NE(presets.find("My sound"), nullptr);
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
    name->clear();
    save->click();
    EXPECT_EQ(presets.values().size(), 1U);
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("unique name"));
}

TEST_F(EqualizerUi, AWrongLayoutPresetCannotReplaceTheCurrentSound)
{
    auto surround = std::make_shared<audio::EqualizerProgram>();
    surround->independent = true;
    ASSERT_TRUE(presets.save(
        {.name = "Surround", .mode = audio::EqualizerMode::surround, .program = surround}
    ));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    const auto before = control.workspace();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    const auto index = choice->findData("Surround");
    choice->setCurrentIndex(index);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, index)));
    EXPECT_EQ(control.workspace(), before);
    EXPECT_TRUE(
        find<QLabel>(panel, "equalizerStatus")->text().contains("different channel layout")
    );
}

TEST_F(EqualizerUi, PresetFileDialogsExportAndImportWithoutChangingPlayback)
{
#if defined(__clang__)
#if __has_feature(thread_sanitizer)
    GTEST_SKIP() << "File dialogs use Qt Gui filesystem workers; covered in Debug and ASan";
#endif
#elif defined(__SANITIZE_THREAD__)
    GTEST_SKIP() << "File dialogs use Qt Gui filesystem workers; covered in Debug and ASan";
#endif
    const auto program = std::make_shared<const audio::EqualizerProgram>(control.program());
    ASSERT_TRUE(presets.save({.name = "Original", .program = program}));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    find<QPushButton>(panel, "equalizerManagePresets")->click();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    choice->setCurrentIndex(choice->findData("Original"));
    const auto path = data_.filePath("export.wiola-eq.json");
    auto choose = [&path](QFileDialog& dialog) {
        if (auto* focused = QApplication::focusWidget())
            focused->clearFocus();
        dialog.selectFile(path);
        static_cast<QDialog&>(dialog).accept();
    };
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{choose};
        find<QPushButton>(panel, "equalizerExportPreset")->click();
    }
    using File = platform::qt::EqualizerPresetFile;
    auto exported = File::read(path, 12);
    ASSERT_TRUE(exported);
    EXPECT_EQ(exported->name, "Original");
    exported->name = "Imported";
    ASSERT_TRUE(File::write(path, *exported, 12));
    const auto before = control.workspace();
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{choose};
        find<QPushButton>(panel, "equalizerImportPreset")->click();
    }
    ASSERT_NE(presets.find("Imported"), nullptr);
    EXPECT_EQ(control.workspace(), before);
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Preset imported"));
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{[](auto& dialog) { dialog.reject(); }};
        find<QPushButton>(panel, "equalizerImportPreset")->click();
    }
    EXPECT_EQ(presets.values().size(), 2U);
}

TEST_F(EqualizerUi, HoldingListenNeverPersistsAndReleaseRestoresAuthoredSettings)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    QCoreApplication::processEvents();
    const auto before = control.workspace();
    const auto keys = settings.allKeys();
    auto* listen = find<QPushButton>(panel, "equalizerAudition");
    ASSERT_TRUE(listen->isEnabled());
    QTest::mousePress(listen, Qt::LeftButton);
    EXPECT_TRUE(control.auditioning());
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Release to return"));
    EXPECT_EQ(control.workspace(), before);
    QTest::mouseRelease(listen, Qt::LeftButton);
    EXPECT_FALSE(control.auditioning());
    EXPECT_EQ(control.workspace(), before);
    EXPECT_EQ(settings.allKeys(), keys);
    QTest::keyPress(listen, Qt::Key_Space);
    EXPECT_TRUE(control.auditioning());
    QTest::keyRelease(listen, Qt::Key_Space);
    EXPECT_FALSE(control.auditioning());
}

TEST_F(EqualizerUi, ListeningCannotRemainLatchedAfterFocusLossHideOrReset)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    QCoreApplication::processEvents();
    auto* listen = find<QPushButton>(panel, "equalizerAudition");
    for (const auto type : {QEvent::Leave, QEvent::FocusOut}) {
        QTest::mousePress(listen, Qt::LeftButton);
        ASSERT_TRUE(control.auditioning());
        if (type == QEvent::FocusOut) {
            QFocusEvent event{type, Qt::OtherFocusReason};
            QApplication::sendEvent(listen, &event);
        } else {
            QEvent event{type};
            QApplication::sendEvent(listen, &event);
        }
        EXPECT_FALSE(control.auditioning());
        EXPECT_FALSE(listen->isDown());
    }
    QTest::mousePress(listen, Qt::LeftButton);
    ASSERT_TRUE(control.auditioning());
    QEvent deactivate{QEvent::WindowDeactivate};
    QApplication::sendEvent(&panel, &deactivate);
    EXPECT_FALSE(control.auditioning());
    QTest::mousePress(listen, Qt::LeftButton);
    ASSERT_TRUE(control.auditioning());
    panel.hide();
    EXPECT_FALSE(control.auditioning());
    panel.show();
    QCoreApplication::processEvents();
    QTest::mousePress(listen, Qt::LeftButton);
    ASSERT_TRUE(control.auditioning());
    find<QPushButton>(panel, "equalizerReset")->click();
    EXPECT_FALSE(control.auditioning());
    EXPECT_FALSE(listen->isDown());
}

TEST_F(EqualizerUi, StreamReplacementEndsListeningAndUnavailableBandsCannotBeAuditioned)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    QCoreApplication::processEvents();
    auto* listen = find<QPushButton>(panel, "equalizerAudition");
    QTest::mousePress(listen, Qt::LeftButton);
    ASSERT_TRUE(control.auditioning());
    open_tone(playback);
    ASSERT_TRUE(await_gui([&] { return !control.auditioning() && !listen->isDown(); }));
    auto program = control.program();
    program.bands[0].frequency = units::Frequency{100000};
    ASSERT_TRUE(control.apply_program(program));
    ASSERT_TRUE(await_gui([&] { return !listen->isEnabled(); }));
    EXPECT_FALSE(control.auditioning());
}

TEST_F(EqualizerUi, RussianRecoveryLabelsUpdateWithoutChangingTheSoundOrDrafts)
{
    QSettings language_settings{data_.filePath("language.ini"), QSettings::IniFormat};
    Localization language{language_settings, {"en"}};
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    control.set_band_gain(0, 3);
    const auto before = control.workspace();
    auto* name = find<QLineEdit>(panel, "equalizerPresetName");
    name->setText("Мой черновик");
    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(find<QPushButton>(panel, "equalizerReset")->text(), "Сбросить эквалайзер");
    auto* listen = find<QPushButton>(panel, "equalizerAudition");
    EXPECT_EQ(listen->text(), "Слушать (удерживать)");
    EXPECT_EQ(listen->accessibleName(), "Удерживайте для прослушивания");
    EXPECT_TRUE(find<QLabel>(panel, "equalizerMode")->text().contains("Стерео"));
    EXPECT_EQ(name->text(), "Мой черновик");
    EXPECT_EQ(control.workspace(), before);
}

TEST_F(EqualizerUi, ChangedSoundsAreClearlyCustomAndOtherModePresetsCanStillBeManaged)
{
    auto saved = std::make_shared<const audio::EqualizerProgram>(control.program());
    ASSERT_TRUE(presets.save({.name = "Original", .program = saved}));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    choice->setCurrentIndex(choice->findData("Original"));
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, choice->currentIndex())));
    control.set_band_gain(0, 3);
    ASSERT_TRUE(await_gui([&] { return choice->currentText() == "Custom sound"; }));
    auto surround = std::make_shared<audio::EqualizerProgram>();
    surround->independent = true;
    ASSERT_TRUE(presets.save(
        {.name = "Surround", .mode = audio::EqualizerMode::surround, .program = surround}
    ));
    panel.hide();
    panel.show();
    choice->setCurrentIndex(choice->findData("Surround"));
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, choice->currentIndex())));
    auto* rename = find<QPushButton>(panel, "equalizerRenamePreset");
    EXPECT_TRUE(rename->isEnabled());
    find<QLineEdit>(panel, "equalizerPresetName")->setText("Surround renamed");
    const auto before = control.workspace();
    rename->click();
    EXPECT_NE(presets.find("Surround renamed"), nullptr);
    EXPECT_EQ(control.workspace(), before);
}

TEST_F(EqualizerUi, BandComparisonChannelAndMeterControlsAreDirectlyVisible)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    QCoreApplication::processEvents();

    for (const auto* name : {"equalizerBands", "equalizerCompareA", "equalizerCompareB",
             "equalizerChannel", "equalizerInputMeter", "equalizerKeepVolume", "equalizerAudition",
             "equalizerSpectrumSmooth", "equalizerSpectrumHold"}) {
        auto* widget = panel.findChild<QWidget*>(name);
        ASSERT_NE(widget, nullptr) << name;
        EXPECT_TRUE(widget->isVisible()) << name;
    }
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    auto* bands = find<QListWidget>(panel, "equalizerBands");
    EXPECT_LT(graph->mapTo(&panel, QPoint{}).x(), bands->mapTo(&panel, QPoint{}).x());
}

TEST_F(EqualizerUi, SavedPresetManagementHasOneDirectReusableDialog)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* manage = find<QPushButton>(panel, "equalizerManagePresets");
    EXPECT_FALSE(manage->isCheckable());
    const auto before = control.workspace();

    manage->click();
    auto* dialog = find<QDialog>(panel, "equalizerPresetDetails");
    EXPECT_TRUE(dialog->isVisible());
    auto* close = dialog->findChild<QDialogButtonBox*>();
    ASSERT_NE(close, nullptr);
    close->button(QDialogButtonBox::Close)->click();
    EXPECT_FALSE(dialog->isVisible());
    manage->click();
    EXPECT_TRUE(dialog->isVisible());
    panel.hide();
    EXPECT_FALSE(dialog->isVisible());
    EXPECT_EQ(control.workspace(), before);
}

TEST_F(EqualizerUi, AnImmediateBandEditPreservesToneChangesFromTheDjWindow)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    DjPanel dj{control, filters, nullptr};
    find<QSlider>(dj, "djBass")->setValue(35);

    auto* frequency = find<QDoubleSpinBox>(panel, "equalizerBandFrequency");
    frequency->setValue(frequency->value() + 10);
    EXPECT_EQ(control.program().tones.bass, 3.5F);
}

TEST_F(EqualizerUi, VisibleBandControlsAndDjFadersShareUndoWithoutReplacingOtherSettings)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    EXPECT_TRUE(find<QListWidget>(panel, "equalizerBands")->isVisible());
    const auto original = control.program();
    DjPanel dj{control, filters, nullptr};
    find<QSlider>(dj, "djBass")->setValue(35);
    EXPECT_EQ(control.program().tones.bass, 3.5F);
    EXPECT_EQ(control.program().bands, original.bands);
    const auto edited = control.program();
    find<QPushButton>(dj, "djResetTone")->click();
    EXPECT_EQ(control.program().tones, audio::ToneSettings{});
    ASSERT_TRUE(await_gui([&] { return find<QPushButton>(panel, "equalizerUndo")->isEnabled(); }));
    find<QPushButton>(panel, "equalizerUndo")->click();
    EXPECT_EQ(control.program(), edited);
    find<QCheckBox>(panel, "equalizerKeepVolume")->setChecked(false);
    EXPECT_FALSE(control.workspace().preserve_volume);
    find<QCheckBox>(panel, "equalizerMatchVolume")->setChecked(false);
    EXPECT_FALSE(control.workspace().match_loudness);
    EXPECT_EQ(find<QProgressBar>(panel, "equalizerInputMeter")->value(), -600);
}

TEST_F(EqualizerUi, WidthHandlesAndSelectedBandResetAreUndoableAndKeepOtherBands)
{
    auto program = control.program();
    program.bands[0].frequency = units::Frequency{1000};
    program.bands[0].gain_db = 6;
    ASSERT_TRUE(control.apply_program(program));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    auto* graph = find<EqualizerGraph>(panel, "equalizerGraph");
    QCoreApplication::processEvents();
    const auto positions = graph->width_positions();
    ASSERT_NE(positions[0], QPointF{});
    QTest::mousePress(graph, Qt::LeftButton, Qt::NoModifier, positions[1].toPoint());
    QTest::mouseMove(graph, (positions[1] + QPointF{30, 0}).toPoint());
    QTest::mouseRelease(graph, Qt::LeftButton, Qt::NoModifier,
        (positions[1] + QPointF{30, 0}).toPoint());
    EXPECT_LT(control.program().bands[0].quality, program.bands[0].quality);
    EXPECT_EQ(control.program().bands[0].frequency, program.bands[0].frequency);
    EXPECT_EQ(control.program().bands[1], program.bands[1]);
    find<QPushButton>(panel, "equalizerUndo")->click();
    EXPECT_EQ(control.program(), program);
    find<QPushButton>(panel, "equalizerResetBand")->click();
    EXPECT_EQ(control.program().bands[0].gain_db, 0);
    EXPECT_EQ(control.program().bands[1], program.bands[1]);
    find<QPushButton>(panel, "equalizerUndo")->click();
    EXPECT_EQ(control.program(), program);
    find<QCheckBox>(panel, "equalizerSpectrumSmooth")->setChecked(false);
    find<QCheckBox>(panel, "equalizerSpectrumHold")->setChecked(true);
    graph->set_spectrum({}, {});
    EXPECT_FALSE(graph->grab().isNull());
}

TEST_F(EqualizerUi, PlaybackMetersAndMeasuredComparisonWorkWithoutLiveSpectrum)
{
    auto route = control.program();
    route = {};
    ASSERT_TRUE(control.apply_program(route));
    ASSERT_TRUE(control.copy_comparison());
    ASSERT_TRUE(control.select_comparison(1));
    route.tones.warmth = 6;
    ASSERT_TRUE(control.apply_program(route));
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    find<QCheckBox>(panel, "equalizerSpectrumEnabled")->setChecked(false);
    find<QCheckBox>(panel, "equalizerMatchVolume")->setChecked(true);
    open_tone(playback);
    for (int block = 0; block < 140 && !control.readings().comparison.ready; ++block) {
        device.advance(audio::SpectrumFeed::hop_frames);
        playback.pump();
        QTest::qWait(25);
    }
    playback.pump();
    const auto reading = control.readings();
    ASSERT_TRUE(reading.comparison.ready);
    EXPECT_LT(reading.comparison_gain, 1);
    EXPECT_GT(reading.input.rms, 0);
    EXPECT_GT(reading.output.rms, 0);
    EXPECT_FALSE(control.spectrum());
    ASSERT_TRUE(await_gui([&] {
        return find<QLabel>(panel, "equalizerMatchStatus")->text().contains("Matched");
    }));
    EXPECT_GT(find<QProgressBar>(panel, "equalizerInputMeter")->value(), -600);

    find<QCheckBox>(panel, "equalizerMatchVolume")->setChecked(false);
    EXPECT_EQ(control.readings().comparison_gain, 1);
    auto boosted = control.program();
    boosted.count = 1;
    boosted.bands[0] = {.id = {1}, .frequency = units::Frequency{1000}, .gain_db = 12};
    ASSERT_TRUE(control.apply_program(boosted));
    playback.set_volume(playback.volume_policy().max_boost);
    device.advance();
    const auto overloaded = control.readings();
    EXPECT_GT(overloaded.output.overloads, 0);
    QTest::qWait(50);
    ASSERT_TRUE(await_gui([&] {
        return find<QLabel>(panel, "equalizerOutputLevel")->text().contains("Overload");
    }));
    const auto before_dismiss = control.workspace();
    auto* dismiss = find<QPushButton>(panel, "equalizerClearPeaks");
    EXPECT_EQ(dismiss->text(), "Clear clipping warnings");
    EXPECT_TRUE(dismiss->toolTip().contains("does not change the sound"));
    dismiss->click();
    EXPECT_FALSE(find<QLabel>(panel, "equalizerOutputLevel")->text().contains("Overload"));
    EXPECT_EQ(control.workspace(), before_dismiss);
    EXPECT_EQ(control.readings().output.overloads, overloaded.output.overloads);
    find<QCheckBox>(panel, "equalizerMatchVolume")->setChecked(false);
    EXPECT_EQ(control.readings().comparison_gain, 1);
    EXPECT_EQ(control.program().tones.warmth, 6);
    playback.stop();
}

TEST_F(EqualizerUi, SpectrumPeakHoldIsOptionalAndClearsWhenDisabled)
{
    EqualizerGraph graph;
    graph.resize(graph.sizeHint());
    graph.show();
    auto loud = std::make_shared<audio::Spectrum>();
    loud->spec = {};
    loud->bins = {
        {units::Frequency{100},   .01 },
        {units::Frequency{1000},  .1  },
        {units::Frequency{10000}, .001}
    };
    auto quiet = std::make_shared<audio::Spectrum>(*loud);
    for (auto& bin : quiet->bins)
        bin.power *= 1e-4;
    graph.set_peak_hold(true);
    graph.set_spectrum(loud, loud);
    graph.set_spectrum(quiet, quiet);
    const auto held = graph.grab().toImage();
    graph.set_peak_hold(false);
    const auto live = graph.grab().toImage();
    EXPECT_NE(held, live);
    graph.set_spectrum({}, {});
    EXPECT_FALSE(graph.grab().isNull());
}

TEST_F(EqualizerUi, RussianListeningLabelsSwitchWithoutEditingAudio)
{
    Localization language{settings, {"en"}};
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    watch(panel);
    panel.show();
    const auto before = control.workspace();
    ASSERT_EQ(language.select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(find<QCheckBox>(panel, "equalizerKeepVolume")->text(),
        QString::fromUtf8("Сохранять громкость"));
    EXPECT_EQ(find<QCheckBox>(panel, "equalizerMatchVolume")->text(),
        QString::fromUtf8("Выровнять громкость A/B"));
    EXPECT_EQ(control.workspace(), before);
}

namespace {

class PresetWriteFailureStore final : public app::EqualizerPresetStore {
public:
    std::vector<app::EqualizerPreset> values;
    bool fail{false};

    std::vector<app::EqualizerPreset> read_presets(float) const override { return values; }

    bool write_presets(const std::vector<app::EqualizerPreset>& proposed) override
    {
        if (fail)
            throw std::runtime_error{"preset storage unavailable"};
        values = proposed;
        return true;
    }
};

} // namespace

TEST_F(EqualizerUi, FailedPresetOrderingRestoresBothListAndPickerWithoutAudioEdits)
{
    PresetWriteFailureStore store;
    for (const auto* name : {"A", "B"})
        store.values.push_back({.name = name,
            .program = std::make_shared<const audio::EqualizerProgram>(control.program())});
    app::EqualizerPresets library{store, 12};
    app::EqualizerControl editing{playback, writer, &library};
    wiola::testing::PlayerControls client{playback, writer, editing};
    EqualizerPanel panel{editing, client.player.handle(), nullptr};
    panel.show();
    find<QPushButton>(panel, "equalizerManagePresets")->click();
    auto* list = find<QListWidget>(panel, "equalizerSavedPresetList");
    const auto before = editing.workspace();
    store.fail = true;
    find<QPushButton>(panel, "equalizerMovePresetDown")->click();
    EXPECT_EQ(library.values()[0].name, "A");
    EXPECT_EQ(list->item(0)->text(), "A");
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Could not save"));
    EXPECT_EQ(editing.workspace(), before);
}

TEST_F(EqualizerUi, PresetPersistenceExceptionsKeepThePreviousLibraryAndSound)
{
    PresetWriteFailureStore store;
    store.values = {
        {.name = "Original",
         .program = std::make_shared<const audio::EqualizerProgram>(control.program())}
    };
    app::EqualizerPresets library{store, control.max_band_gain()};
    app::EqualizerControl editing{playback, writer, &library};
    wiola::testing::PlayerControls client{playback, writer, editing};
    EqualizerPanel panel{editing, client.player.handle(), nullptr};
    panel.show();
    const auto before = editing.workspace();
    find<QPushButton>(panel, "equalizerManagePresets")->click();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    choice->setCurrentIndex(choice->findData("Original"));
    auto* name = find<QLineEdit>(panel, "equalizerPresetName");
    store.fail = true;

    for (const auto* command :
        {"equalizerSavePreset", "equalizerRenamePreset", "equalizerDeletePreset"}) {
        name->setText("New name");
        find<QPushButton>(panel, command)->click();
        EXPECT_EQ(library.values().size(), 1);
        EXPECT_NE(library.find("Original"), nullptr);
        EXPECT_EQ(editing.workspace(), before);
        EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Could not save"));
        choice->setCurrentIndex(choice->findData("Original"));
    }
}

TEST_F(EqualizerUi, RejectedPresetAndToneCommandsRestoreTheAcceptedControls)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    const auto before = control.workspace();
    playback.stop_accepting();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    choice->setCurrentIndex(0);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 0)));
    EXPECT_EQ(control.workspace(), before);
    choice->setCurrentIndex(1);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 1)));
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Could not apply"));

    DjPanel dj{control, filters, nullptr};
    find<QSlider>(dj, "djBass")->setValue(20);
    EXPECT_EQ(control.workspace(), before);
    EXPECT_EQ(find<QSlider>(dj, "djBass")->value(), 0);
    find<QCheckBox>(panel, "equalizerKeepVolume")->setChecked(false);
    EXPECT_EQ(control.workspace(), before);
    EXPECT_TRUE(find<QCheckBox>(panel, "equalizerKeepVolume")->isChecked());
}

TEST_F(EqualizerUi, StaleSelectedBandCannotLatchAudition)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* listen = find<QPushButton>(panel, "equalizerAudition");
    ASSERT_TRUE(listen->isEnabled());
    ASSERT_TRUE(control.apply_program({}));
    ASSERT_TRUE(QMetaObject::invokeMethod(listen, "pressed"));

    EXPECT_FALSE(control.auditioning());
    EXPECT_FALSE(listen->isDown());
    EXPECT_TRUE(find<QLabel>(panel, "equalizerStatus")->text().contains("Select an enabled band"));
}

TEST_F(EqualizerUi, InvalidPresetImportsAndCancelledExportsKeepTheWorkingSound)
{
#if defined(__clang__)
#if __has_feature(thread_sanitizer)
    GTEST_SKIP() << "File dialogs use Qt Gui filesystem workers; covered in Debug and ASan";
#endif
#elif defined(__SANITIZE_THREAD__)
    GTEST_SKIP() << "File dialogs use Qt Gui filesystem workers; covered in Debug and ASan";
#endif
    PresetWriteFailureStore store;
    const app::EqualizerPreset original{.name = "Original",
        .program = std::make_shared<const audio::EqualizerProgram>(control.program())};
    store.values = {original};
    app::EqualizerPresets library{store, control.max_band_gain()};
    app::EqualizerControl editing{playback, writer, &library};
    wiola::testing::PlayerControls client{playback, writer, editing};
    EqualizerPanel panel{editing, client.player.handle(), nullptr};
    panel.show();
    find<QPushButton>(panel, "equalizerManagePresets")->click();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    auto* status = find<QLabel>(panel, "equalizerStatus");
    const auto before = editing.workspace();
    auto* saved = find<QListWidget>(panel, "equalizerSavedPresetList");
    saved->setCurrentRow(-1);
    find<QPushButton>(panel, "equalizerExportPreset")->click();
    EXPECT_TRUE(status->text().contains("Select a saved preset"));
    choice->setCurrentIndex(choice->findData("Original"));
    saved->setCurrentRow(0);
    {
        wiola::testing::ModalAnswer<QFileDialog> cancel{[](auto& dialog) { dialog.reject(); }};
        find<QPushButton>(panel, "equalizerExportPreset")->click();
    }
    const auto path = data_.filePath("incoming.wiola-eq.json");
    {
        QFile invalid{path};
        ASSERT_TRUE(invalid.open(QIODevice::WriteOnly));
        invalid.write("not a preset");
    }
    const auto choose = [&path](QFileDialog& dialog) {
        dialog.selectFile(path);
        static_cast<QDialog&>(dialog).accept();
    };
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{choose};
        find<QPushButton>(panel, "equalizerImportPreset")->click();
    }
    EXPECT_TRUE(status->text().contains("not a supported EQ preset"));
    auto imported = original;
    imported.name = "Imported";
    ASSERT_TRUE(platform::qt::EqualizerPresetFile::write(path, imported, control.max_band_gain()));
    store.fail = true;
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{choose};
        find<QPushButton>(panel, "equalizerImportPreset")->click();
    }
    EXPECT_TRUE(status->text().contains("Could not save"));
    const auto output = data_.filePath("export.wiola-eq.json");
    choice->setCurrentIndex(choice->findData("Original"));
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{[&](QFileDialog& dialog) {
            dialog.selectFile(output);
            static_cast<QDialog&>(dialog).accept();
            QDir{}.mkdir(output);
        }};
        find<QPushButton>(panel, "equalizerExportPreset")->click();
    }
    EXPECT_TRUE(status->text().contains("Could not export"));
    EXPECT_EQ(editing.workspace(), before);
    EXPECT_EQ(library.values().size(), 1);
}

TEST_F(EqualizerUi, PresetFeedbackMayCloseItsEditorWithoutRetargetingTheAcceptedSound)
{
    auto panel = std::make_unique<EqualizerPanel>(control, commands.player.handle(), nullptr);
    auto* browser = panel->findChild<EqualizerPresetBrowser*>();
    ASSERT_NE(browser, nullptr);
    QObject::connect(browser, &EqualizerPresetBrowser::changed, [&] { panel.reset(); });
    auto* picker = find<QComboBox>(*panel, "equalizerPresets");
    const auto flat = picker->findText("Flat");
    ASSERT_GE(flat, 0);
    picker->setCurrentIndex(flat);
    ASSERT_TRUE(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, flat)));

    EXPECT_EQ(panel, nullptr);
    EXPECT_EQ(control.program().count, 0);
}

TEST_F(EqualizerUi, PresetFeedbackFollowsNativeEditsUndoAndLibraryChanges)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    auto* picker = find<QComboBox>(panel, "equalizerPresets");
    ASSERT_TRUE(
        std::get<app::ControlEffect>(commands.player.apply_preset({"builtin:rock"})).changed
    );
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "Rock"; }));
    control.set_band_gain(0, 3);
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "Custom sound"; }));
    ASSERT_TRUE(control.undo());
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "Rock"; }));

    const auto& comparison = control.workspace().modes[static_cast<std::size_t>(control.mode())];
    ASSERT_TRUE(presets.save({.name = "External",
        .program = comparison.versions[comparison.active]}));
    const auto id = presets.values().back().id;
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "External"; }));
    ASSERT_TRUE(presets.rename(id, "Renamed externally"));
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "Renamed externally"; }));
    ASSERT_TRUE(presets.remove(id));
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "Rock"; }));
}

TEST_F(EqualizerUi, TwoNativeClientsObserveTheSameGuiPresetAndBypassEffects)
{
    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    panel.show();
    const auto first = commands.player.handle();
    const auto second = commands.player.handle();
    std::vector<app::PresetState> left, right;
    auto left_subscription =
        first.get()->observe([&](const auto& value) { left.push_back(*value.player.equalizer); });
    auto right_subscription =
        second.get()->observe([&](const auto& value) { right.push_back(*value.player.equalizer); });
    auto* picker = find<QComboBox>(panel, "equalizerPresets");
    const auto rock = picker->findText("Rock");
    ASSERT_GE(rock, 0);
    picker->setCurrentIndex(rock);
    ASSERT_TRUE(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, rock)));
    first.get()->synchronize();
    ASSERT_FALSE(left.empty());
    ASSERT_FALSE(right.empty());
    EXPECT_EQ(left.back(), right.back());
    EXPECT_EQ(left.back().matched, app::EqualizerPresetId{"builtin:rock"});

    ASSERT_TRUE(std::get<app::ControlEffect>(second.get()->apply_preset({"builtin:jazz"})).changed);
    first.get()->synchronize();
    EXPECT_EQ(left.back(), right.back());
    EXPECT_EQ(left.back().matched, app::EqualizerPresetId{"builtin:jazz"});
    ASSERT_TRUE(await_gui([&] { return picker->currentText() == "Jazz"; }));
    find<QCheckBox>(panel, "equalizerEnabled")->setChecked(false);
    second.get()->synchronize();
    EXPECT_EQ(left.back(), right.back());
    EXPECT_FALSE(left.back().enabled);
    EXPECT_EQ(left.back().matched, app::EqualizerPresetId{"builtin:jazz"});
    EXPECT_EQ(left.front().matched, app::EqualizerPresetId{"builtin:rock"});
}

TEST_F(EqualizerUi, RejectedOrRetiredPresetRequestsRestoreTheAcceptedSelection)
{
    app::VolumeControl listener{playback, writer};
    auto player = std::make_unique<app::PlayerControl>(playback, listener);
    player->bind_equalizer(control.handle());
    ASSERT_TRUE(std::get<app::ControlEffect>(player->apply_preset({"builtin:rock"})).changed);
    auto surround = std::make_shared<audio::EqualizerProgram>();
    surround->independent = true;
    ASSERT_TRUE(presets.save(
        {.name = "Wrong mode", .mode = audio::EqualizerMode::surround, .program = surround}
    ));
    EqualizerPanel panel{control, player->handle(), nullptr};
    panel.show();
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    const auto accepted = control.workspace();
    const auto wrong = choice->findData("Wrong mode");
    ASSERT_GE(wrong, 0);
    choice->setCurrentIndex(wrong);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, wrong)));
    EXPECT_EQ(control.workspace(), accepted);
    EXPECT_EQ(choice->currentText(), "Rock");

    player.reset();
    const auto jazz = choice->findText("Jazz");
    ASSERT_GE(jazz, 0);
    choice->setCurrentIndex(jazz);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, jazz)));
    EXPECT_EQ(control.workspace(), accepted);
    EXPECT_EQ(choice->currentText(), "Rock");
}

TEST_F(EqualizerUi, ObservationOnlyCustomEntryCannotRelabelAnAcceptedPreset)
{
    ASSERT_TRUE(
        std::get<app::ControlEffect>(commands.player.apply_preset({"builtin:rock"})).changed
    );

    EqualizerPanel panel{control, commands.player.handle(), nullptr};
    auto* choice = find<QComboBox>(panel, "equalizerPresets");
    const auto accepted = control.workspace();

    choice->setCurrentIndex(0);
    ASSERT_TRUE(QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, 0)));

    EXPECT_EQ(choice->currentText(), "Rock");
    EXPECT_EQ(control.workspace(), accepted);
    EXPECT_EQ(std::get<app::PresetState>(commands.player.preset_state()).matched,
        app::EqualizerPresetId{"builtin:rock"});
}

TEST_F(EqualizerUi, RetiredBasicClientCannotLeaveAnUnacceptedBypassFlagDisplayed)
{
    app::VolumeControl listener{playback, writer};
    auto player = std::make_unique<app::PlayerControl>(playback, listener);
    player->bind_equalizer(control.handle());

    EqualizerPanel panel{control, player->handle(), nullptr};
    auto* enabled = find<QCheckBox>(panel, "equalizerEnabled");
    ASSERT_TRUE(enabled->isChecked());
    const auto accepted = control.workspace();

    player.reset();
    enabled->setChecked(false);

    EXPECT_TRUE(enabled->isChecked());
    EXPECT_EQ(control.workspace(), accepted);
}
