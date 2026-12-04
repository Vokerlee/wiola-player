#include <wiola/qt/storage/sound_tools_store.hpp>

#include <QSettings>
#include <QTemporaryDir>
#include <QVariantMap>
#include <gtest/gtest.h>

#include <limits>

using namespace wiola;

TEST(SoundToolsStorage, RoundTripsEveryControlAndLeavesOtherPreferencesUntouched)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    platform::qt::QtSoundToolsStore store{settings};
    EXPECT_EQ(store.read_sound_tools(), audio::SoundToolsSettings{});
    settings.setValue("equalizer/enabled", false);
    audio::SoundToolsSettings saved;
    saved.enabled = false;
    saved.deesser = {.enabled = true, .amount = .7F, .frequency = units::Frequency{7500}};
    saved.compression = {.enabled = true, .amount = .2F};
    saved.rumble = {.enabled = true, .frequency = units::Frequency{80}};

    store.write_sound_tools(saved);
    settings.sync();
    QSettings reopened{settings.fileName(), QSettings::IniFormat};
    EXPECT_EQ(platform::qt::QtSoundToolsStore{reopened}.read_sound_tools(), saved);
    EXPECT_FALSE(settings.value("equalizer/enabled").toBool());

    auto invalid = saved;
    invalid.rumble.frequency = units::Frequency{0};
    EXPECT_THROW(store.write_sound_tools(invalid), std::invalid_argument);
    EXPECT_EQ(store.read_sound_tools(), saved);
}

TEST(SoundToolsStorage, UnsupportedOrMalformedRecordsRestoreBypassedDefaultsWithoutRewriting)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    platform::qt::QtSoundToolsStore store{settings};
    audio::SoundToolsSettings saved;
    saved.deesser.enabled = saved.compression.enabled = saved.rumble.enabled = true;
    store.write_sound_tools(saved);
    const auto accepted = settings.value("sound-tools/settings").toMap();

    const auto rejected = [&](const char* key, QVariant value) {
        auto corrupted = accepted;
        corrupted[QString::fromLatin1(key)] = value;
        settings.setValue("sound-tools/settings", corrupted);
        EXPECT_EQ(store.read_sound_tools(), audio::SoundToolsSettings{});
        EXPECT_EQ(settings.value("sound-tools/settings").toMap(), corrupted);
    };
    rejected("version", 2);
    rejected("enabled", "true");
    rejected("deesser-amount", "invalid");
    rejected("compression-amount", 2.);
    rejected("rumble-frequency", 0.);
    rejected("deesser-frequency", std::numeric_limits<double>::quiet_NaN());
}
