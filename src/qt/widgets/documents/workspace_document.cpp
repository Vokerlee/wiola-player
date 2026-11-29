/**
 * @file
 * @brief Incrementally populated folder workspace document.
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

#include "workspace_document.hpp"

#include <qt/localization/text.hpp>
#include <qt/widgets/tracks/track_browser.hpp>
#include <wiola/library/records.hpp>
#include <wiola/qt/paths.hpp>

#include <QHBoxLayout>
#include <QVBoxLayout>

#include <utility>

namespace wiola::gui {

WorkspaceDocument::WorkspaceDocument(QWidget* parent)
    : QWidget{parent}
{
    setObjectName("workspaceDocument");
    projection_timer_.setSingleShot(true);
    projection_timer_.setInterval(25);
    connect(&projection_timer_, &QTimer::timeout, this, &WorkspaceDocument::show_projection);

    heading_ = new QLabel{this};
    heading_->setObjectName("workspaceHeading");

    QFont font = heading_->font();
    font.setBold(true);
    heading_->setFont(font);

    status_ = new QLabel{this};
    status_->setObjectName("workspaceStatus");

    recursive_ = Text::make<QCheckBox>(this, [] { return Text::tr("Include subfolders"); });
    recursive_->setObjectName("workspaceRecursive");

    rescan_ = Text::make<QPushButton>(this, [] { return Text::tr("Rescan"); });
    rescan_->setObjectName("rescanWorkspace");

    cancel_ = Text::make<QPushButton>(this, [] { return Text::tr("Cancel"); });
    cancel_->setObjectName("cancelWorkspaceScan");

    progress_ = new QProgressBar{this};
    progress_->setObjectName("workspaceProgress");
    progress_->setTextVisible(false);

    play_ = Text::make<QPushButton>(this, [] { return Text::tr("Play selection"); });
    play_->setObjectName("playWorkspaceSelection");

    append_ = Text::make<QPushButton>(this, [] { return Text::tr("Add to play queue"); });
    append_->setObjectName("appendWorkspaceSelection");

    browser_ = new TrackBrowser{TrackCapabilities::workspace(), this};
    Text::bind(browser_->table(), &QWidget::setAccessibleName,
        [] { return Text::tr("Workspace tracks"); });

    QHBoxLayout* controls = new QHBoxLayout;
    controls->addWidget(recursive_);
    controls->addStretch();
    controls->addWidget(rescan_);
    controls->addWidget(cancel_);

    QHBoxLayout* playback = new QHBoxLayout;
    playback->addWidget(play_);
    playback->addWidget(append_);
    playback->addStretch();

    QVBoxLayout* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(heading_);
    layout->addLayout(controls);
    layout->addLayout(playback);
    layout->addWidget(progress_);
    layout->addWidget(status_);
    layout->addWidget(browser_);

    connect(rescan_, &QPushButton::clicked, [this] {
        if (rescan_observer_)
            rescan_observer_(recursive_->isChecked());
    });

    connect(cancel_, &QPushButton::clicked, [this] {
        if (cancel_observer_)
            cancel_observer_();
    });

    connect(play_, &QPushButton::clicked, [this] {
        if (play_observer_)
            play_observer_();
    });

    connect(append_, &QPushButton::clicked, [this] {
        if (append_observer_)
            append_observer_();
    });

    connect(browser_, &TrackBrowser::row_activated, this, [this](TrackRowId) {
        if (play_observer_)
            play_observer_();
    });

    connect(browser_, &TrackBrowser::command_requested, this, [this](TrackCommand command) {
        switch (command) {
        case TrackCommand::transfer:
            if (transfer_active_observer_)
                transfer_active_observer_();
            break;
        case TrackCommand::transfer_destination:
            if (transfer_destination_observer_)
                transfer_destination_observer_();
            break;
        case TrackCommand::apply_order:
            if (apply_order_observer_)
                apply_order_observer_();
            break;
        default:
            break;
        }
    });

    set_busy(false);
    Text::on_change(*this, [this] { render_status(); });
}

void WorkspaceDocument::begin(const library::WorkspaceRecord& workspace, std::uint64_t generation)
{
    if (!source_.begin(workspace, generation))
        return;

    projection_timer_.stop();
    workspace_id_ = workspace.id;
    heading_->setText(platform::qt::QtPathAdapter::to_qt(workspace.root));
    recursive_->setChecked(workspace.recursive);
    scan_status_ = app::WorkspaceScanStatus::running;
    waiting_for_batch_ = true;
    scan_error_ = {};
    render_status();
    browser_->table().defer_browser_restore();
    show_projection();
    set_busy(true);
}

bool WorkspaceDocument::show_batch(const app::WorkspaceScanBatch& batch,
    const library::LibraryRepository* repository)
{
    if (!source_.apply(batch, repository))
        return false;

    queue_projection(repository, batch.status != app::WorkspaceScanStatus::running);

    if (batch.status == app::WorkspaceScanStatus::complete)
        browser_->table().finish_browser_restore();

    waiting_for_batch_ = false;
    scan_status_ = batch.status;
    scan_error_ = batch.error;
    set_busy(scan_status_ == app::WorkspaceScanStatus::running);
    render_status();

    return true;
}

void WorkspaceDocument::render_status()
{
    status_->setText(waiting_for_batch_
            ? Text::tr("Scanning...")
            : Text::tr("%n tracks", nullptr, static_cast<int>(source_.size())));

    if (scan_status_ == app::WorkspaceScanStatus::failed) {
        QString reason;

        switch (scan_error_) {
        case app::WorkspaceScanError::limit_exceeded:
            reason = Text::tr("Scan limit reached; narrow the folder or use a non-recursive scan");
            break;
        case app::WorkspaceScanError::permission_denied:
            reason = Text::tr("Folder access denied; useful rows were retained");
            break;
        case app::WorkspaceScanError::unsupported_formats:
            reason =
                Text::tr("No supported audio formats are configured; useful rows were retained");
            break;
        case app::WorkspaceScanError::rejected:
            reason = Text::tr("Scan queue is full; try again after another scan finishes");
            break;
        case app::WorkspaceScanError::unreadable_root:
            reason = Text::tr("Folder is unavailable");
            break;
        default:
            reason = Text::tr("Scan failed; useful rows were retained");
            break;
        }

        status_->setText(status_->text() + " — " + reason);
        status_->setProperty("status", "error");
    } else if (scan_status_ == app::WorkspaceScanStatus::cancelled) {
        status_->setText(Text::tr("%n tracks — cancelled", nullptr,
            static_cast<int>(source_.size())));
        status_->setProperty("status", "ready");
    }

    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
}

bool WorkspaceDocument::show_media_revision(const library::LibraryRepository& repository,
    const library::MediaId& media)
{
    const auto id = WorkspaceTrackId{workspace_id_, media};
    const auto* before = source_.row(id);
    const auto location = before ? before->location_key : std::string{};

    if (!source_.update_media(repository, media))
        return false;

    const auto* row = source_.row(id);

    if (row && row->location_key == location && !projection_timer_.isActive()) {
        browser_->update_rows({*row}, &repository);
        projected_revision_ = source_.revision();
    } else
        queue_projection(&repository, false);

    return true;
}

void WorkspaceDocument::show_library(const library::LibraryRepository& repository)
{
    browser_->show_library(repository);
}

void WorkspaceDocument::show_cancelled()
{
    projection_timer_.stop();
    show_projection();
    source_.cancel();
    waiting_for_batch_ = false;
    scan_status_ = app::WorkspaceScanStatus::cancelled;
    render_status();
    set_busy(false);
}

void WorkspaceDocument::queue_projection(const library::LibraryRepository* repository,
    bool immediate)
{
    projection_repository_ = repository;
    if (immediate || source_.size() < TrackTableModel::asynchronous_projection_threshold) {
        projection_timer_.stop();
        show_projection();
    } else if (!projection_timer_.isActive())
        projection_timer_.start();
}

void WorkspaceDocument::show_projection()
{
    if (projected_revision_ == source_.revision())
        return;

    browser_->show_rows(source_.rows(), {}, projection_repository_);
    projected_revision_ = source_.revision();
}

void WorkspaceDocument::set_busy(bool busy)
{
    progress_->setVisible(busy);
    cancel_->setVisible(busy);

    progress_->setRange(0, busy ? 0 : 1);
    rescan_->setEnabled(!busy);
    cancel_->setEnabled(busy);
    status_->setProperty("status", busy ? "busy" : "ready");
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
}

void WorkspaceDocument::on_rescan_requested(std::function<void(bool recursive)> observer)
{
    rescan_observer_ = std::move(observer);
}

void WorkspaceDocument::on_cancel_requested(std::function<void()> observer)
{
    cancel_observer_ = std::move(observer);
}

std::vector<TrackRowId> WorkspaceDocument::chosen_rows() const
{
    return browser_->table().chosen_rows();
}

std::vector<SelectedTrack> WorkspaceDocument::selection() const
{
    std::vector<SelectedTrack> result;

    for (const auto& id : browser_->table().chosen_rows())
        if (const auto* row = source_.row(id))
            result.push_back({row->media, row->id, row->location});

    return result;
}

std::vector<std::filesystem::path> WorkspaceDocument::chosen_paths() const
{
    std::vector<std::filesystem::path> paths;

    for (const auto& selected : selection())
        if (!selected.location.empty())
            paths.push_back(selected.location);

    return paths;
}

std::vector<std::filesystem::path> WorkspaceDocument::displayed_paths() const
{
    std::vector<std::filesystem::path> paths;

    for (const auto& id : browser_->table().displayed_rows())
        if (const auto* row = source_.row(id); row && !row->location.empty())
            paths.push_back(row->location);

    return paths;
}

void WorkspaceDocument::on_apply_order_requested(std::function<void()> observer)
{
    apply_order_observer_ = std::move(observer);
}

void WorkspaceDocument::on_play_requested(std::function<void()> observer)
{
    play_observer_ = std::move(observer);
}

void WorkspaceDocument::on_append_requested(std::function<void()> observer)
{
    append_observer_ = std::move(observer);
}

void WorkspaceDocument::on_transfer_active_requested(std::function<void()> observer)
{
    transfer_active_observer_ = std::move(observer);
}

void WorkspaceDocument::on_transfer_destination_requested(std::function<void()> observer)
{
    transfer_destination_observer_ = std::move(observer);
}

} // namespace wiola::gui
