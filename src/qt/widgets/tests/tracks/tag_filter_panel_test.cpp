/**
 * @file
 * @brief Include/exclude tag filter chip regression tests.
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

#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <qt/widgets/tracks/tag_filter_panel.hpp>
#include <wiola/presentation/tracks/track_view_state.hpp>

#include <QApplication>
#include <QComboBox>
#include <QScrollArea>
#include <gtest/gtest.h>

#include <algorithm>

namespace {

TEST(TagFilterPanel, AddsIncludeExcludeAndRemovableChips)
{
    wiola::gui::TagFilterPanel panel;
    QLineEdit* key = panel.findChild<QLineEdit*>("tagFilterKey");
    QLineEdit* value = panel.findChild<QLineEdit*>("tagFilterValue");

    ASSERT_NE(key, nullptr);
    ASSERT_NE(value, nullptr);

    std::vector<wiola::library::TagFilter> filters;
    panel.on_edit([&](wiola::gui::TagFilterEdit edit) {
        if (edit.kind == wiola::gui::TagFilterEdit::Kind::add)
            filters.push_back(edit.filter);
        else
            std::erase(filters, edit.filter);

        wiola::gui::TrackViewState state;
        state.query.filters = filters;
        filters = wiola::gui::normalized_track_view_state(std::move(state)).query.filters;
        panel.show_filters(filters);
    });

    key->setText(" Genre ");
    value->setText(" Jazz ");
    panel.findChild<QPushButton*>("includeTagFilter")->click();

    ASSERT_EQ(filters.size(), 1);
    EXPECT_EQ(filters[0].key, "genre");
    EXPECT_EQ(filters[0].value, "jazz");
    EXPECT_EQ(filters[0].mode, wiola::library::TagFilterMode::include);

    key->setText("Mood");
    value->clear();
    panel.findChild<QPushButton*>("excludeTagFilter")->click();

    ASSERT_EQ(filters.size(), 2);
    EXPECT_EQ(filters[1].key, "mood");
    EXPECT_TRUE(filters[1].value.empty());
    EXPECT_EQ(filters[1].mode, wiola::library::TagFilterMode::exclude);

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    const QList<QPushButton*> chips = panel.findChildren<QPushButton*>("tagFilterChip");

    ASSERT_EQ(chips.size(), 2);

    chips.front()->click();
    ASSERT_EQ(filters.size(), 1);
    EXPECT_EQ(filters.front().key, "mood");
}

TEST(TagFilterPanel, AdvancedFiltersOfferKnownNamesAndKeepManyChipsWithinThePanel)
{
    wiola::gui::TagFilterPanel panel;
    panel.resize(360, 240);
    panel.show();

    auto* toggle = panel.findChild<QToolButton*>("tagFilterDisclosure");

    ASSERT_NE(toggle, nullptr);
    EXPECT_FALSE(toggle->isChecked());

    toggle->click();

    auto* picker = panel.findChild<QComboBox*>();

    ASSERT_NE(picker, nullptr);

    panel.suggest_keys({"mood", "genre"});
    EXPECT_EQ(picker->count(), 2);

    picker->setEditText("my own tag");
    panel.suggest_keys({"mood", "genre", "year"});
    EXPECT_EQ(picker->currentText(), "my own tag");

    std::vector<wiola::library::TagFilter> filters;

    for (int index = 0; index < 20; ++index)
        filters.push_back({.key = "tag" + std::to_string(index), .value = "value"});

    panel.show_filters(filters);
    QApplication::processEvents();

    auto* scroll = panel.findChild<QScrollArea*>();

    ASSERT_NE(scroll, nullptr);
    EXPECT_TRUE(scroll->isVisible());
    EXPECT_LE(scroll->width(), panel.width());

    toggle->click();
    EXPECT_FALSE(picker->isVisible());
}

TEST(TagFilterPanel, RejectsBlankAndNormalizedDuplicateFilters)
{
    wiola::gui::TagFilterPanel panel;
    QLineEdit* key = panel.findChild<QLineEdit*>("tagFilterKey");
    QLineEdit* value = panel.findChild<QLineEdit*>("tagFilterValue");

    int changes = 0;
    wiola::gui::TrackViewState state;
    panel.on_edit([&](wiola::gui::TagFilterEdit edit) {
        auto next = state;
        next.query.filters.push_back(edit.filter);
        next = wiola::gui::normalized_track_view_state(std::move(next));

        if (next != state)
            ++changes;

        state = std::move(next);
        panel.show_filters(state.query.filters);
    });

    key->setText(" ");
    panel.findChild<QPushButton*>("includeTagFilter")->click();
    EXPECT_EQ(changes, 0);

    key->setText("Genre");
    value->setText("Jazz");
    panel.findChild<QPushButton*>("includeTagFilter")->click();
    EXPECT_EQ(changes, 1);

    key->setText(" genre ");
    value->setText(" jazz ");
    panel.findChild<QPushButton*>("includeTagFilter")->click();
    EXPECT_EQ(changes, 1);
}

TEST(TagFilterPanel, UnavailableFiltersStayHiddenWhenRestoredOrPlacedInACustomLayout)
{
    wiola::gui::TagFilterPanel panel;
    panel.set_available(false);
    panel.show_filters({
        {"Mood", "Calm", wiola::library::TagFilterMode::include}
    });
    panel.show();
    QApplication::processEvents();

    auto* disclosure = panel.findChild<QToolButton*>("tagFilterDisclosure");

    ASSERT_NE(disclosure, nullptr);
    EXPECT_FALSE(disclosure->isVisible());
    EXPECT_FALSE(panel.findChild<QPushButton*>("tagFilterChip")->isVisible());
    EXPECT_FALSE(panel.findChild<QLineEdit*>("tagFilterValue")->isVisible());

    panel.set_available(true);
    EXPECT_TRUE(disclosure->isVisible());
    EXPECT_TRUE(panel.findChild<QPushButton*>("tagFilterChip")->isVisible());
}

TEST(TagFilterPanel, EmbeddedNullValuesCannotCreateAFilterOrDiscardTheDraft)
{
    wiola::gui::TagFilterPanel panel;
    auto* key = panel.findChild<QLineEdit*>("tagFilterKey");
    auto* value = panel.findChild<QLineEdit*>("tagFilterValue");
    auto* include = panel.findChild<QPushButton*>("includeTagFilter");
    ASSERT_NE(key, nullptr);
    ASSERT_NE(value, nullptr);
    ASSERT_NE(include, nullptr);
    int edits{};
    panel.on_edit([&](auto) { ++edits; });
    const auto invalid = QString::fromUtf8("bad\0tag", 7);
    key->setText("Mood");
    value->setText(invalid);
    include->click();
    EXPECT_EQ(edits, 0);
    EXPECT_EQ(key->text(), "Mood");
    EXPECT_EQ(value->text(), invalid);
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
