/**
 * @file
 * @brief Native semantic theme regression tests.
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

#include <qt/tests/support/atomic_output.hpp>
#include <qt/widgets/appearance/artwork_presentation.hpp>
#include <qt/widgets/appearance/theme_manager.hpp>

#include <QApplication>
#include <QEvent>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <vector>

namespace {

using namespace wiola::gui;

QByteArray bytes(const QString& path)
{
    QFile file{path};

    if (!file.open(QIODevice::ReadOnly))
        return {};

    return file.readAll();
}

class PaletteClosure final : public QObject {
public:
    explicit PaletteClosure(std::unique_ptr<ThemeManager>& manager)
        : manager_{manager}
    {
    }

private:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::ApplicationPaletteChange)
            manager_.reset();
        return false;
    }

    std::unique_ptr<ThemeManager>& manager_;
};

TEST(ThemeManager, ChangedObserverMayReleaseTheManagerAfterAcceptance)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    QObject receiver;
    auto manager = std::make_unique<ThemeManager>(settings);
    QObject::connect(manager.get(), &ThemeManager::theme_changed, &receiver,
        [&](auto) { manager.reset(); });

    EXPECT_EQ(manager->select(ThemeChoice::dark), ThemeError::none);
    EXPECT_FALSE(manager);

    ThemeState stored;

    ASSERT_EQ(read_theme_json(bytes(directory.filePath("theme.json")), stored), ThemeError::none);
    EXPECT_EQ(stored.selected, ThemeChoice::dark);
}

TEST(ThemeManager, PaletteDeliveryMayReleaseTheManagerBeforeItsOwnNotification)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    auto manager = std::make_unique<ThemeManager>(settings);
    PaletteClosure observer{manager};
    qApp->installEventFilter(&observer);
    EXPECT_EQ(manager->select(ThemeChoice::dark), ThemeError::none);
    EXPECT_FALSE(manager);

    ThemeState stored;

    ASSERT_EQ(read_theme_json(bytes(directory.filePath("theme.json")), stored), ThemeError::none);
    EXPECT_EQ(stored.selected, ThemeChoice::dark);
}

TEST(ThemeManager, PersistsAcceptedColorsKeepsCustomAcrossPresetsAndPublishesOneGeneration)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    ThemeColors custom = theme_colors(Theme::light);
    custom.window = QColor{"#f0f0f0"};
    {
        ThemeManager manager{settings};
        int changes{};
        QObject::connect(&manager, &ThemeManager::theme_changed, &manager, [&](auto) {
            ++changes;
            EXPECT_EQ(manager.select(ThemeChoice::light), ThemeError::busy);
        });

        const auto initial = manager.generation();

        ASSERT_EQ(manager.set_custom(custom), ThemeError::none);
        EXPECT_EQ(manager.colors(), custom);
        EXPECT_EQ(manager.generation(), initial + 1);
        EXPECT_EQ(changes, 1);
        EXPECT_EQ(QApplication::palette().color(QPalette::Window), custom.window);
        EXPECT_EQ(manager.set_custom(custom), ThemeError::none);
        EXPECT_EQ(changes, 1);
        ASSERT_EQ(manager.select(ThemeChoice::dark), ThemeError::none);
        EXPECT_EQ(manager.colors(), theme_colors(Theme::dark));
        ASSERT_EQ(manager.select(ThemeChoice::custom), ThemeError::none);
        EXPECT_EQ(manager.colors(), custom);
        EXPECT_EQ(changes, 3);
    }

    ThemeManager restored{settings};

    EXPECT_EQ(restored.state().selected, ThemeChoice::custom);
    EXPECT_EQ(restored.colors(), custom);
}

TEST(ThemeManager, InvalidContrastAlphaAndFailedWritesRetainAcceptedPaletteAndGeneration)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    bool fail{};
    ThemeManager manager{settings, [&](const auto& path) {
                             return std::make_unique<wiola::testing::FaultAtomicOutput>(path, fail);
                         }};
    auto custom = theme_colors(Theme::light);
    custom.window = QColor{"#f0f0f0"};
    ASSERT_EQ(manager.set_custom(custom), ThemeError::none);

    const auto generation = manager.generation();
    const auto before = manager.export_json();
    auto invalid = custom;
    invalid.text = invalid.surface;
    EXPECT_EQ(manager.set_custom(invalid), ThemeError::invalid);

    invalid = custom;
    invalid.window.setAlpha(50);
    EXPECT_EQ(manager.set_custom(invalid), ThemeError::invalid);

    fail = true;
    EXPECT_EQ(manager.select(ThemeChoice::dark), ThemeError::io);
    EXPECT_EQ(manager.export_json(), before);
    EXPECT_EQ(manager.generation(), generation);
    EXPECT_EQ(QApplication::palette().color(QPalette::Window), custom.window);
}

TEST(ThemeManager, BoundedAllowlistedImportsAndFutureFilesPreserveTheAcceptedDefinition)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    ThemeManager manager{settings};

    ASSERT_EQ(manager.select(ThemeChoice::dark), ThemeError::none);

    auto exported = manager.export_json();
    ThemeState decoded;

    ASSERT_EQ(read_theme_json(exported, decoded), ThemeError::none);
    EXPECT_EQ(decoded, manager.state());

    auto document = QJsonDocument::fromJson(exported).object();
    document.insert("execute", "anything");
    EXPECT_EQ(manager.import_json(QJsonDocument{document}.toJson()), ThemeError::invalid);
    EXPECT_EQ(manager.import_json(QByteArray(16 * 1024 + 1, ' ')), ThemeError::invalid);
    EXPECT_EQ(manager.import_json(R"({"version":99})"), ThemeError::unsupported_version);
    EXPECT_EQ(manager.export_json(), exported);

    const QByteArray future = R"({"version":99,"definition":"preserved"})";
    {
        QFile file{directory.filePath("theme.json")};

        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write(future), future.size());
    }

    ThemeManager newer{settings};

    EXPECT_EQ(newer.restore_error(), ThemeError::unsupported_version);
    EXPECT_EQ(newer.select(ThemeChoice::custom), ThemeError::unsupported_version);
    EXPECT_EQ(bytes(directory.filePath("theme.json")), future);
}

TEST(ThemeManager, PresetsAndCustomMetricsRoundTripWithoutLosingPersonalAppearance)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    const ThemeStyle personal{5, 9, 115};
    {
        ThemeManager manager{settings};

        ASSERT_EQ(manager.set_custom(theme_colors(Theme::dark), personal), ThemeError::none);

        for (const auto& preset : theme_presets()) {
            ASSERT_EQ(manager.select(preset.choice), ThemeError::none);
            EXPECT_EQ(manager.style(), preset.style);
            EXPECT_EQ(manager.colors(), theme_colors(preset.palette));

            ThemeState decoded;

            ASSERT_EQ(read_theme_json(manager.export_json(), decoded), ThemeError::none);
            EXPECT_EQ(decoded, manager.state());
            EXPECT_EQ(decoded.custom_style, personal);
        }

        ASSERT_EQ(manager.select(ThemeChoice::custom), ThemeError::none);
        EXPECT_EQ(manager.style(), personal);
    }

    ThemeManager restored{settings};

    EXPECT_EQ(restored.style(), personal);
    EXPECT_EQ(restored.colors(), theme_colors(Theme::dark));

    const auto accepted = restored.export_json();
    auto invalid = personal;
    invalid.corner_radius = -1;
    EXPECT_EQ(restored.set_custom(restored.colors(), invalid), ThemeError::invalid);
    EXPECT_EQ(restored.export_json(), accepted);
}

TEST(ThemeManager, LegacyColorsMigrateAndMalformedMetricsNeverReplaceAcceptedState)
{
    ThemeState accepted;
    auto object = QJsonDocument::fromJson(write_theme_json(accepted)).object();
    object.insert("version", 1);
    object.remove("style");

    ThemeState decoded;

    ASSERT_EQ(read_theme_json(QJsonDocument{object}.toJson(), decoded), ThemeError::none);
    EXPECT_EQ(decoded, accepted);

    object = QJsonDocument::fromJson(write_theme_json(accepted)).object();

    for (const auto& metric : theme_style_metrics()) {
        for (const QJsonValue value :
            {QJsonValue{metric.minimum - 1}, QJsonValue{metric.maximum + 1},
                QJsonValue{metric.minimum + 0.5}, QJsonValue{"invalid"}, QJsonValue{}}) {
            auto invalid = object;
            auto style = invalid.value("style").toObject();
            style.insert(metric.key, value);
            invalid.insert("style", style);
            EXPECT_EQ(read_theme_json(QJsonDocument{invalid}.toJson(), decoded),
                ThemeError::invalid);
            EXPECT_EQ(decoded, accepted);
        }

        auto invalid = object;
        auto style = invalid.value("style").toObject();
        style.remove(metric.key);
        invalid.insert("style", style);
        EXPECT_EQ(read_theme_json(QJsonDocument{invalid}.toJson(), decoded), ThemeError::invalid);
        EXPECT_EQ(decoded, accepted);
    }
}

TEST(ThemeManager, SharedGuiOwnersReuseOneStateAndPaletteChangesInvalidateArtworkPlaceholders)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    std::weak_ptr<ThemeManager> observer;
    {
        auto first = ThemeManager::acquire(settings), second = ThemeManager::acquire(settings);

        ASSERT_EQ(first, second);

        observer = first;

        QWidget widget;
        widget.ensurePolished();

        ArtworkPresentationService artwork;
        const wiola::library::MediaId id{"missing"};
        const auto before = artwork.cover(widget, id, {});

        ASSERT_EQ(first->select(ThemeChoice::dark), ThemeError::none);

        QCoreApplication::processEvents();

        const auto after = artwork.cover(widget, id, {});

        EXPECT_NE(before.cacheKey(), after.cacheKey());
        EXPECT_EQ(artwork.statistics().decodes, 0);
        EXPECT_EQ(second->state().selected, ThemeChoice::dark);
    }
    EXPECT_TRUE(observer.expired());
}

TEST(ThemeManager, ASecondSettingsProfileCannotReplaceAnActiveAppearanceOwner)
{
    QTemporaryDir directory;
    QSettings first{directory.filePath("first.ini"), QSettings::IniFormat};
    QSettings second{directory.filePath("second.ini"), QSettings::IniFormat};
    const auto owner = ThemeManager::acquire(first);
    const auto accepted = owner->state();

    EXPECT_THROW(static_cast<void>(ThemeManager::acquire(second)), std::logic_error);
    EXPECT_EQ(owner->state(), accepted);
    EXPECT_EQ(ThemeManager::acquire(first), owner);
}

TEST(ThemeManager, InvalidLegacyColorsFallBackToAUsablePalette)
{
    QTemporaryDir directory;
    QSettings settings{directory.filePath("legacy.ini"), QSettings::IniFormat};
    settings.setValue("theme/custom/window", "not-a-color");
    settings.setValue("theme/name", "custom");
    ThemeManager manager{settings};

    EXPECT_EQ(manager.colors(), theme_colors(Theme::light));
    EXPECT_TRUE(theme_contrast_error(manager.colors()).isEmpty());
}

TEST(ThemeJson, EveryMalformedFieldKeepsTheLastAcceptedTheme)
{
    const ThemeState initial;
    const auto valid = QJsonDocument::fromJson(write_theme_json(initial)).object();
    std::vector<QJsonObject> invalid;
    auto object = valid;
    object["version"] = 1.5;
    invalid.push_back(object);
    object = valid;
    object["selected"] = "unknown-preset";
    invalid.push_back(object);
    object = valid;
    object["style"] = "not-an-object";
    invalid.push_back(object);
    object = valid;
    auto style = object["style"].toObject();
    style.remove(theme_style_metrics().front().key);
    object["style"] = style;
    invalid.push_back(object);
    object = valid;
    style = object["style"].toObject();
    style[theme_style_metrics().front().key] = "not-a-number";
    object["style"] = style;
    invalid.push_back(object);

    for (const auto& value : {QJsonValue{false}, QJsonValue{"#nothex"}, QJsonValue{"#00000000"}}) {
        object = valid;
        auto colors = object["custom"].toObject();
        colors[theme_color_descriptors().front().key] = value;
        object["custom"] = colors;
        invalid.push_back(object);
    }

    for (const auto& malformed : invalid) {
        auto accepted = initial;
        EXPECT_EQ(read_theme_json(QJsonDocument{malformed}.toJson(), accepted),
            ThemeError::invalid);
        EXPECT_EQ(accepted, initial);
    }

    auto accepted = initial;
    EXPECT_EQ(read_theme_json(QByteArray(32 * 1024, 'x'), accepted), ThemeError::invalid);
    EXPECT_EQ(accepted, initial);
    auto bad_choice = initial;
    bad_choice.selected = static_cast<ThemeChoice>(-1);
    EXPECT_TRUE(write_theme_json(bad_choice).isEmpty());
}

TEST(ThemeDocument, IncompleteAndUnreadablePalettesCannotReplaceTheAcceptedProfile)
{
    const ThemeState initial;
    const auto envelope = QJsonDocument::fromJson(write_theme_json(initial)).object();
    const auto colors = envelope["custom"].toObject();
    auto incomplete = colors;
    incomplete.remove(incomplete.keys().front());
    auto unreadable = colors;
    for (auto item = unreadable.begin(); item != unreadable.end(); ++item)
        item.value() = "#000000";
    for (const auto& invalid : {incomplete, unreadable}) {
        auto input = envelope;
        input["custom"] = invalid;
        auto accepted = initial;
        EXPECT_EQ(read_theme_json(QJsonDocument{input}.toJson(), accepted), ThemeError::invalid);
        EXPECT_EQ(accepted, initial);
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "minimal");

    QApplication app{argc, argv};

    ::testing::InitGoogleTest(&argc, argv);

    return RUN_ALL_TESTS();
}
