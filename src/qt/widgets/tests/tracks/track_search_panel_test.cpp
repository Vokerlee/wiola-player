/**
 * @file
 * @brief Multi-field search panel regression tests.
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
#include <qt/widgets/tracks/track_search_panel.hpp>

#include <QApplication>
#include <gtest/gtest.h>

namespace {

TEST(TrackSearchPanel, EmitsSimultaneousFieldsAndClearsEachIndependently)
{
    wiola::gui::TrackSearchPanel panel;
    QLineEdit* title = panel.findChild<QLineEdit*>("searchTitle");
    QLineEdit* artist = panel.findChild<QLineEdit*>("searchArtist");
    QLineEdit* album = panel.findChild<QLineEdit*>("searchAlbum");

    ASSERT_NE(title, nullptr);
    ASSERT_NE(artist, nullptr);
    ASSERT_NE(album, nullptr);

    std::optional<wiola::library::SearchQuery> query;
    panel.on_changed([&](wiola::library::SearchQuery changed) { query = std::move(changed); });

    title->setText(" My Song ");
    artist->setText(" The Artist ");
    album->setText(" Great Album ");
    ASSERT_TRUE(query.has_value());
    EXPECT_EQ(query->title, " My Song ");
    EXPECT_EQ(query->artist, " The Artist ");
    EXPECT_EQ(query->album, " Great Album ");

    panel.findChild<QPushButton*>("clearSearchArtist")->click();
    EXPECT_EQ(query->title, " My Song ");
    EXPECT_TRUE(query->artist.empty());
    EXPECT_EQ(query->album, " Great Album ");
    EXPECT_EQ(title->text(), " My Song ");
    EXPECT_EQ(album->text(), " Great Album ");

    panel.show_results(3, 10);
    EXPECT_EQ(panel.findChild<QLabel*>("trackSearchResults")->text(), "3 of 10 tracks");
}

TEST(TrackSearchPanel, ResetClearsEveryField)
{
    wiola::gui::TrackSearchPanel panel;
    QLineEdit* title = panel.findChild<QLineEdit*>("searchTitle");
    QLineEdit* artist = panel.findChild<QLineEdit*>("searchArtist");
    QLineEdit* album = panel.findChild<QLineEdit*>("searchAlbum");

    title->setText("Title");
    artist->setText("Artist");
    album->setText("Album");

    std::optional<wiola::library::SearchQuery> query;
    panel.on_changed([&](wiola::library::SearchQuery changed) { query = std::move(changed); });
    panel.findChild<QPushButton*>("resetTrackSearch")->click();

    EXPECT_TRUE(title->text().isEmpty());
    EXPECT_TRUE(artist->text().isEmpty());
    EXPECT_TRUE(album->text().isEmpty());
    ASSERT_TRUE(query.has_value());
    EXPECT_TRUE(query->title.empty());
    EXPECT_TRUE(query->artist.empty());
    EXPECT_TRUE(query->album.empty());
}

TEST(TrackSearchPanel, HiddenTagSearchKeepsSavedValuesAndStandardSearchAvailable)
{
    wiola::gui::TrackSearchPanel panel;
    panel.set_custom_tags_visible(false);
    panel.show_query({.tags = "saved mood"});
    panel.show();

    auto* more = panel.findChild<QToolButton*>("advancedTrackSearch");
    auto* tags = panel.findChild<QLineEdit*>("searchTags");

    ASSERT_NE(more, nullptr);
    ASSERT_NE(tags, nullptr);
    EXPECT_FALSE(more->isChecked());
    EXPECT_EQ(tags->text(), "saved mood");

    more->setChecked(true);
    QApplication::processEvents();

    EXPECT_FALSE(tags->isVisible());
    EXPECT_TRUE(panel.findChild<QLineEdit*>("searchArtist")->isVisible());
    EXPECT_TRUE(panel.findChild<QLineEdit*>("searchAlbum")->isVisible());

    panel.set_custom_tags_visible(true);
    EXPECT_TRUE(tags->isVisible());
    EXPECT_EQ(tags->text(), "saved mood");
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
