#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <fakes/resource.hpp>
#include <wiola/app/playback/playback_service.hpp>
#include <wiola/app/playback/sound_tools_control.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <thread>

using namespace wiola;

namespace {

class FilterStore final : public app::SoundToolsStore {
public:
    audio::SoundToolsSettings value;
    int writes{0};
    bool fail{false};

    audio::SoundToolsSettings read_sound_tools() const override { return value; }

    void write_sound_tools(const audio::SoundToolsSettings& next) override
    {
        if (fail)
            throw std::runtime_error{"store unavailable"};
        value = next;
        ++writes;
    }
};

} // namespace

TEST(SoundToolsControl, RestoresWithoutWritingAndRejectsInvalidEditsAtomically)
{
    auto processor = core::Lease<audio::SoundTools>::make();
    FilterStore store;
    store.value.deesser.enabled = true;
    app::SoundToolsControl control{processor, store};
    EXPECT_EQ(control.settings(), store.value);
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(control.readings().compression_db, 0);

    auto rejected = control.settings();
    rejected.compression.amount = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(control.apply(rejected));
    EXPECT_EQ(control.settings(), store.value);
    EXPECT_EQ(store.writes, 0);

    ASSERT_TRUE(control.reset());
    EXPECT_EQ(control.settings(), audio::SoundToolsSettings{});
    EXPECT_EQ(store.writes, 1);
}

TEST(SoundToolsControl, SavingFailureKeepsTheAudibleStateAndResetCanRecover)
{
    auto processor = core::Lease<audio::SoundTools>::make();
    FilterStore store;
    app::SoundToolsControl control{processor, store};
    auto changed = control.settings();
    changed.compression.enabled = true;
    store.fail = true;

    EXPECT_THROW(static_cast<void>(control.apply(changed)), std::runtime_error);
    EXPECT_EQ(control.settings(), changed);
    EXPECT_EQ(processor->settings(), changed);
    EXPECT_NE(store.value, changed);

    store.fail = false;
    ASSERT_TRUE(control.reset());
    EXPECT_EQ(control.settings(), store.value);
    EXPECT_EQ(store.value, audio::SoundToolsSettings{});
}

TEST(SoundToolsControl, RetainedProcessorSurvivesItsPlaybackComposition)
{
    FilterStore store;
    std::unique_ptr<app::SoundToolsControl> control;
    {
        app::PlaybackService playback{wiola::testing::passive_output,
            wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
                return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
            })};
        control = std::make_unique<app::SoundToolsControl>(playback.sound_tools(), store);
    }

    auto changed = control->settings();
    changed.rumble.enabled = true;
    EXPECT_TRUE(control->apply(changed));
    EXPECT_EQ(store.value, changed);
    EXPECT_TRUE(control->reset());
}

TEST(SoundToolsControl, PlaybackPreparesTheStageInItsRealRenderChain)
{
    audio::Source* source{};
    app::PlaybackService playback{[&](audio::Source& input) {
                                      source = &input;
                                      return std::make_unique<wiola::testing::FakeOutput>();
                                  },
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    FilterStore store;
    store.value.deesser.enabled = true;
    app::SoundToolsControl control{playback.sound_tools(), store};

    static_cast<void>(playback.open({wiola::testing::resource("test.wav", "test")}));
    while (playback.reading())
        std::this_thread::yield();
    static_cast<void>(playback.pump());
    ASSERT_TRUE(playback.loaded());
    ASSERT_NE(source, nullptr);
    ASSERT_EQ(playback.play(), engine::CommandResult::accepted);
    std::array<float, 128> samples{};
    static_cast<void>(source->render(samples));

    EXPECT_TRUE(control.readings().deesser_available);
    EXPECT_EQ(control.settings(), store.value);
}
