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
#include "listening_tools.hpp"
#include "panel.hpp"
#include "preset_browser.hpp"
#include "response_graph.hpp"
#include "session_tools.hpp"

#include <qt/localization/text.hpp>
#include <qt/widgets/appearance/presentation_tokens.hpp>
#include <wiola/audio/spectrum_capture.hpp>

#include <QCheckBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>
#include <vector>

namespace wiola::gui {
namespace {

constexpr int preferred_visible_bands{10};

} // namespace

EqualizerPanel::EqualizerPanel(app::EqualizerControl& equalizer, app::PlayerControl::Handle player,
    QWidget* parent)
    : QWidget(parent, Qt::Window)
    , equalizer_(equalizer)
    , player_{std::move(player)}
    , listening_(new EqualizerListeningTools{equalizer, this})
    , presets_(new EqualizerPresetBrowser{equalizer, player_, this})
    , session_tools_(new EqualizerSessionTools{equalizer, this})
    , graph_(new EqualizerGraph{this})
    , editor_(new EqualizerBandEditor{this})
    , bands_(new QListWidget{this})
    , enabled_(Text::make<QCheckBox>(this, [] { return Text::tr("Equalizer"); }))
    , spectrum_enabled_(Text::make<QCheckBox>(this, [] { return Text::tr("Live spectrum"); }))
    , freeze_(Text::make<QCheckBox>(this, [] { return Text::tr("Freeze spectrum"); }))
    , listen_(Text::make<QPushButton>(this, [] { return Text::tr("Listen (hold)"); }))
    , add_(new QPushButton{QStringLiteral("+"), this})
    , remove_(new QPushButton{QStringLiteral("−"), this})
    , reset_band_(Text::make<QPushButton>(this, [] { return Text::tr("Reset band"); }))
    , preamp_(new QLabel{this})
    , status_(new QLabel{this})
    , timer_(new QTimer{this})
{
    setObjectName("equalizerPanel");
    Text::bind(*this, &QWidget::setWindowTitle, [] { return Text::tr("Equalizer"); });
    Text::bind(*enabled_, &QWidget::setAccessibleName, [] { return Text::tr("Enable equalizer"); });
    Text::bind(*bands_, &QWidget::setAccessibleName, [] { return Text::tr("Equalizer bands"); });
    enabled_->setObjectName("equalizerEnabled");
    spectrum_enabled_->setObjectName("equalizerSpectrumEnabled");
    freeze_->setObjectName("equalizerSpectrumFreeze");
    bands_->setObjectName("equalizerBands");
    listen_->setObjectName("equalizerAudition");
    listen_->installEventFilter(this);
    Text::bind(*listen_, &QWidget::setAccessibleName, [] { return Text::tr("Hold to listen"); });
    Text::bind(*reset_band_, &QWidget::setAccessibleName,
        [] { return Text::tr("Reset selected band"); });
    Text::bind(*add_, &QWidget::setAccessibleName, [] { return Text::tr("Add band"); });
    Text::bind(*add_, &QWidget::setToolTip, [] { return Text::tr("Add band"); });
    Text::bind(*remove_, &QWidget::setAccessibleName, [] { return Text::tr("Remove band"); });
    Text::bind(*remove_, &QWidget::setToolTip, [] { return Text::tr("Remove band"); });
    for (auto* button : {add_, remove_, reset_band_, listen_}) {
        button->setProperty("appearanceRole", "quiet");
        button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    }
    add_->setObjectName("equalizerAddBand");
    remove_->setObjectName("equalizerRemoveBand");
    reset_band_->setObjectName("equalizerResetBand");
    preamp_->setObjectName("equalizerPreamp");
    status_->setObjectName("equalizerStatus");
    preamp_->setWordWrap(true);
    status_->setWordWrap(true);
    spectrum_enabled_->setChecked(true);
    bands_->setTextElideMode(Qt::ElideRight);
    bands_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    bands_->setMinimumWidth(fontMetrics().averageCharWidth() * 14);

    constexpr PresentationTokens tokens;
    auto* window_layout = new QVBoxLayout{this};
    window_layout->setContentsMargins(0, 0, 0, 0);
    auto* viewport = new QScrollArea{this};
    viewport->setObjectName("equalizerWindowScroll");
    viewport->setWidgetResizable(true);
    viewport->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget{viewport};
    auto* layout = new QVBoxLayout{content};
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    viewport->setWidget(content);
    window_layout->addWidget(viewport);
    bands_->setMinimumHeight(fontMetrics().height() * preferred_visible_bands +
        2 * bands_->frameWidth());
    layout->setSpacing(tokens.player.section_spacing);
    auto* toolbar = new QHBoxLayout;
    toolbar->addWidget(enabled_);
    toolbar->addStretch();
    auto* dj = Text::make<QPushButton>(this, [] { return Text::tr("DJ tools…"); });
    dj->setObjectName("equalizerDjTools");
    connect(dj, &QPushButton::clicked, this, &EqualizerPanel::dj_requested);
    toolbar->addWidget(dj);
    toolbar->addWidget(preamp_);
    layout->addLayout(toolbar);
    layout->addWidget(presets_);

    auto* spectrum_tools = new QGridLayout;
    spectrum_tools->addWidget(spectrum_enabled_, 0, 0);
    spectrum_tools->addWidget(freeze_, 0, 1);
    auto* smooth = Text::make<QCheckBox>(this, [] { return Text::tr("Smooth spectrum"); });
    auto* hold = Text::make<QCheckBox>(this, [] { return Text::tr("Hold spectrum peaks"); });
    smooth->setObjectName("equalizerSpectrumSmooth");
    hold->setObjectName("equalizerSpectrumHold");
    smooth->setChecked(true);
    spectrum_tools->addWidget(smooth, 1, 0);
    spectrum_tools->addWidget(hold, 1, 1);
    spectrum_tools->setColumnStretch(0, 1);
    spectrum_tools->setColumnStretch(1, 1);
    connect(smooth, &QCheckBox::toggled, this,
        [this](bool on) { equalizer_.set_spectrum_smoothing(on); });
    connect(hold, &QCheckBox::toggled, graph_, &EqualizerGraph::set_peak_hold);

    connect(listening_, &EqualizerListeningTools::changed, this, &EqualizerPanel::synchronize);
    connect(listening_, &EqualizerListeningTools::failed, status_, &QLabel::setText);
    connect(presets_, &EqualizerPresetBrowser::changed, this, &EqualizerPanel::synchronize);
    connect(presets_, &EqualizerPresetBrowser::message, status_, &QLabel::setText);
    connect(session_tools_, &EqualizerSessionTools::changed, this, &EqualizerPanel::synchronize);
    connect(session_tools_, &EqualizerSessionTools::failed, status_, &QLabel::setText);

    auto* workspace = new QSplitter{Qt::Horizontal, content};
    workspace->setObjectName("equalizerWorkspace");
    workspace->setChildrenCollapsible(false);
    auto* graph_area = new QWidget{workspace};
    auto* graph_layout = new QVBoxLayout{graph_area};
    graph_layout->setContentsMargins(0, 0, 0, 0);
    graph_layout->addWidget(graph_, 1);
    auto* sidebar = new QWidget{workspace};
    auto* sidebar_layout = new QVBoxLayout{sidebar};
    sidebar_layout->setContentsMargins(0, 0, 0, 0);
    sidebar_layout->addWidget(session_tools_);

    auto* lower = new QSplitter{Qt::Vertical, sidebar};
    lower->setObjectName("equalizerBandSplitter");
    lower->setChildrenCollapsible(false);
    auto* list_pane = new QWidget{lower};
    auto* list_layout = new QVBoxLayout{list_pane};
    list_layout->setContentsMargins(0, 0, 0, 0);
    auto* heading = new QHBoxLayout;
    heading->addWidget(Text::make<QLabel>(list_pane, [] { return Text::tr("Bands"); }));
    heading->addStretch();
    heading->addWidget(add_);
    heading->addWidget(remove_);
    list_layout->addLayout(heading);
    list_layout->addWidget(bands_, 1);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    Text::bind(*listen_, &QWidget::setToolTip, [] {
        return Text::tr("Hold to hear only this frequency range on all channels. Release to return "
                        "to your EQ. Nothing is saved.");
    });
    connect(listen_, &QPushButton::pressed, this, [this] {
        if (!equalizer_.audition(selected_)) {
            listen_->setDown(false);
            status_->setText(
                Text::tr("Select an enabled band within this track's frequency range.")
            );
            return;
        }
        refresh_response();
        refresh_status();
    });
    connect(listen_, &QPushButton::released, this, &EqualizerPanel::end_audition);
    buttons->addWidget(reset_band_);
    Text::bind(*reset_band_, &QWidget::setToolTip, [] {
        return Text::tr("Return this band to a flat Bell at the same frequency. Other bands are "
                        "kept. Undo restores changes.");
    });
    connect(reset_band_, &QPushButton::clicked, this, [this] {
        const auto found = std::ranges::find(program_.view(), selected_, &audio::EqualizerBand::id);
        if (found != program_.view().end())
            edit_band({.id = found->id, .frequency = found->frequency, .channel = found->channel});
    });
    list_layout->addLayout(buttons);
    buttons->addWidget(listen_);
    lower->addWidget(list_pane);
    lower->addWidget(editor_);
    lower->setStretchFactor(0, 3);
    lower->setStretchFactor(1, 2);
    lower->setSizes({fontMetrics().height() * 20, fontMetrics().height() * 18});
    sidebar_layout->addWidget(lower, 1);
    workspace->addWidget(graph_area);
    workspace->addWidget(sidebar);
    workspace->setStretchFactor(0, 3);
    workspace->setStretchFactor(1, 2);
    workspace->setSizes({fontMetrics().averageCharWidth() * 88,
        fontMetrics().averageCharWidth() * 52});
    layout->addWidget(workspace, 1);
    graph_layout->addLayout(spectrum_tools);

    auto* help = Text::make<QLabel>(this, [] {
        return Text::tr("Drag points for frequency/gain, side handles for width · Arrow keys: "
                        "frequency/gain · Delete: remove");
    });
    help->setWordWrap(true);
    graph_layout->addWidget(help);
    graph_layout->addWidget(listening_);
    layout->addWidget(status_);

    connect(enabled_, &QCheckBox::toggled, this, [this](bool enabled) {
        auto* player = player_.get();
        if (!player) {
            const QSignalBlocker block{enabled_};
            enabled_->setChecked(program_.enabled);
            status_->setText(Text::tr("Could not apply these filter settings."));
            return;
        }
        const QPointer<EqualizerPanel> alive{this};
        const auto result = player->set_equalizer_enabled(enabled);
        if (!alive)
            return;
        synchronize();
        const auto* effect = std::get_if<app::ControlEffect>(&result);
        if (!effect)
            status_->setText(Text::tr("Could not apply these filter settings."));
        else if (effect->durability == app::ControlDurability::failed)
            status_->setText(
                Text::tr("The sound changed but could not be saved. You can still use Undo.")
            );
    });
    connect(add_, &QPushButton::clicked, this, [this] { add_band(1000.0, 0.0F); });
    connect(remove_, &QPushButton::clicked, this, [this] { remove_band(selected_); });
    connect(bands_, &QListWidget::currentRowChanged, this, [this](int row) {
        select_band(row >= 0 && row < static_cast<int>(program_.count)
                ? program_.bands[static_cast<std::size_t>(row)].id
                : audio::EqualizerBandId{});
    });
    auto* remove_shortcut = new QShortcut{QKeySequence::Delete, bands_};
    remove_shortcut->setContext(Qt::WidgetShortcut);
    connect(remove_shortcut, &QShortcut::activated, this, [this] { remove_band(selected_); });
    connect(graph_, &EqualizerGraph::band_selected, this,
        [this](qulonglong id) { select_band({id}); });
    connect(graph_, &EqualizerGraph::editing_started, this, [this] { equalizer_.begin_edit(); });
    connect(graph_, &EqualizerGraph::editing_finished, this, [this] {
        try {
            equalizer_.finish_edit();
        } catch (const std::exception&) {
            status_->setText(Text::tr("Could not save EQ settings. You can still use Undo."));
        }
        session_tools_->refresh();
    });
    connect(graph_, &EqualizerGraph::band_edited, this, &EqualizerPanel::edit_band);
    connect(graph_, &EqualizerGraph::band_added, this, &EqualizerPanel::add_band);
    connect(graph_, &EqualizerGraph::remove_requested, this,
        [this](qulonglong id) { remove_band({id}); });
    connect(editor_, &EqualizerBandEditor::band_edited, this, &EqualizerPanel::edit_band);
    connect(spectrum_enabled_, &QCheckBox::toggled, this, [this] { spectrum_subscription(); });
    connect(freeze_, &QCheckBox::toggled, this, [this] {
        refresh_status();
        poll();
    });
    timer_->setInterval(static_cast<int>(tokens.equalizer.refresh_interval.count()));
    connect(timer_, &QTimer::timeout, this, &EqualizerPanel::poll);
    Text::on_change(*this, [this] {
        rebuild_rows();
        refresh_status();
    });
    synchronize();
    resize(std::min(screen()->availableGeometry().width(), fontMetrics().averageCharWidth() * 160),
        std::min(screen()->availableGeometry().height(), fontMetrics().height() * 52));
}

EqualizerPanel::~EqualizerPanel()
{
    equalizer_.end_audition();
    static_cast<void>(equalizer_.set_spectrum_enabled(false));
}

void EqualizerPanel::end_audition()
{
    const bool was_listening = equalizer_.auditioning() || listen_->isDown();
    equalizer_.end_audition();
    listen_->setDown(false);
    if (was_listening && isVisible()) {
        refresh_response();
        refresh_status();
    }
}

bool EqualizerPanel::event(QEvent* event)
{
    if (event->type() == QEvent::WindowDeactivate)
        end_audition();
    return QWidget::event(event);
}

bool EqualizerPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == listen_ &&
        (event->type() == QEvent::FocusOut || event->type() == QEvent::Leave ||
            event->type() == QEvent::Hide ||
            (event->type() == QEvent::EnabledChange && !listen_->isEnabled())))
        end_audition();
    return QWidget::eventFilter(watched, event);
}

void EqualizerPanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        bands_->setMinimumHeight(fontMetrics().height() * preferred_visible_bands +
            2 * bands_->frameWidth());
}

void EqualizerPanel::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    synchronize();
    spectrum_subscription();
    timer_->start();
}

void EqualizerPanel::hideEvent(QHideEvent* event)
{
    end_audition();
    timer_->stop();
    static_cast<void>(equalizer_.set_spectrum_enabled(false));
    spectrum_.reset();
    spectrum_stale_ = true;
    graph_->set_spectrum({}, {});
    const QSignalBlocker freeze_block{freeze_};
    freeze_->setChecked(false);
    QWidget::hideEvent(event);
}

void EqualizerPanel::rebuild_rows()
{
    const QSignalBlocker block{bands_};
    bands_->clear();
    for (std::size_t index = 0; index < program_.count; ++index) {
        const auto& band = program_.bands[index];
        const auto name = QString{"%1. %2 · %3 Hz"}
                              .arg(index + 1)
                              .arg(EqualizerBandEditor::filter_name(band.kind))
                              .arg(locale().toString(band.frequency.hz(), 'g', 5));
        auto* item = new QListWidgetItem{name, bands_};
        item->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(band.id.value));
        item->setToolTip(name);
        if (!band.enabled || !equalizer_.band_active(index))
            item->setForeground(palette().brush(QPalette::Disabled, QPalette::Text));
        if (band.id == selected_)
            bands_->setCurrentItem(item);
    }
}

void EqualizerPanel::select_band(audio::EqualizerBandId id)
{
    end_audition();
    const auto found = std::ranges::find(program_.view(), id, &audio::EqualizerBand::id);
    selected_ = found == program_.view().end() ? audio::EqualizerBandId{} : id;
    graph_->select_band(selected_);
    const auto index = static_cast<std::size_t>(found - program_.view().begin());
    editor_->set_band(found == program_.view().end() ? std::nullopt : std::optional{*found},
        equalizer_.max_band_gain(), equalizer_.band_active(index),
        std::max(EqualizerGraph::maximum_frequency, spec_.sample_rate.hz() / 2.0));
    remove_->setEnabled(selected_.value != 0);
    reset_band_->setEnabled(selected_.value != 0);
    refresh_response();
    listen_->setEnabled(selected_.value != 0 && equalizer_.band_active(index));
    const QSignalBlocker block{bands_};
    bands_->setCurrentRow(selected_.value ? static_cast<int>(index) : -1);
}

void EqualizerPanel::synchronize()
{
    listening_->refresh();
    presets_->refresh();
    session_tools_->refresh();
    program_ = equalizer_.program();
    spec_ = equalizer_.stream_spec();
    if (std::ranges::find(program_.view(), selected_, &audio::EqualizerBand::id) ==
        program_.view().end())
        selected_ = program_.count ? program_.bands[0].id : audio::EqualizerBandId{};
    const QSignalBlocker enabled_block{enabled_};
    enabled_->setChecked(program_.enabled);
    std::array<bool, audio::EqualizerProgram::capacity> active{};
    for (std::size_t index = 0; index < program_.count; ++index)
        active[index] = equalizer_.band_active(index);
    graph_->set_program(program_, active, equalizer_.max_band_gain());
    rebuild_rows();
    select_band(selected_);
    add_->setEnabled(program_.count < audio::EqualizerProgram::capacity);
    refresh_status();
}

void EqualizerPanel::apply(audio::EqualizerProgram program)
{
    try {
        if (equalizer_.apply_program(program)) {
            synchronize();
            return;
        }
    } catch (const std::exception&) {
        synchronize();
        status_->setText(
            Text::tr("The sound changed but could not be saved. You can still use Undo.")
        );
        return;
    }
    synchronize();
    status_->setText(Text::tr("Could not apply these filter settings."));
}

void EqualizerPanel::edit_band(audio::EqualizerBand band)
{
    auto proposed = equalizer_.program();
    const auto found = std::ranges::find(proposed.view(), band.id, &audio::EqualizerBand::id);
    if (found == proposed.view().end())
        return;
    proposed.bands[static_cast<std::size_t>(found - proposed.view().begin())] = band;
    apply(std::move(proposed));
}

void EqualizerPanel::add_band(double frequency, float gain)
{
    if (program_.count == audio::EqualizerProgram::capacity)
        return;
    auto proposed = equalizer_.program();
    std::uint64_t id{1};
    while (std::ranges::any_of(proposed.view(),
        [id](const auto& band) { return band.id.value == id; }))
        ++id;
    selected_ = {id};
    proposed.bands[proposed.count++] = {.id = selected_,
        .frequency = units::Frequency{frequency},
        .gain_db = gain};
    apply(std::move(proposed));
}

void EqualizerPanel::remove_band(audio::EqualizerBandId id)
{
    const auto found = std::ranges::find(program_.view(), id, &audio::EqualizerBand::id);
    if (found == program_.view().end())
        return;
    auto proposed = equalizer_.program();
    const auto index = static_cast<std::size_t>(found - program_.view().begin());
    for (auto next = index; next + 1 < proposed.count; ++next)
        proposed.bands[next] = proposed.bands[next + 1];
    proposed.bands[--proposed.count] = {};
    selected_ = proposed.count ? proposed.bands[std::min(index, proposed.count - 1)].id
                               : audio::EqualizerBandId{};
    apply(std::move(proposed));
}

void EqualizerPanel::refresh_response()
{
    std::vector<double> frequencies;
    constexpr int count{PresentationTokens{}.equalizer.response_points};
    frequencies.reserve(count + program_.count * 33);
    const auto ratio = EqualizerGraph::maximum_frequency / EqualizerGraph::minimum_frequency;
    for (int index = 0; index < count; ++index)
        frequencies.push_back(EqualizerGraph::minimum_frequency *
            std::pow(ratio, static_cast<double>(index) / (count - 1)));
    for (const auto& band : program_.view()) {
        for (int offset = -16; offset <= 16; ++offset) {
            const auto frequency =
                band.frequency.hz() * std::pow(2.0, offset / (8.0 * band.quality));
            if (frequency >= EqualizerGraph::minimum_frequency &&
                frequency <= EqualizerGraph::maximum_frequency)
                frequencies.push_back(frequency);
        }
    }
    std::ranges::sort(frequencies);
    frequencies.erase(std::ranges::unique(frequencies).begin(), frequencies.end());
    std::vector<QPointF> response;
    response.reserve(frequencies.size());
    for (const auto frequency : frequencies) {
        const auto value = equalizer_.response_db(units::Frequency{frequency});
        response.emplace_back(frequency, value.value_or(std::numeric_limits<double>::quiet_NaN()));
    }
    graph_->set_response(std::move(response));
    std::vector<QPointF> selected_response;
    const auto selected = std::ranges::find(program_.view(), selected_, &audio::EqualizerBand::id);
    if (selected != program_.view().end() && program_.enabled &&
        equalizer_.band_active(static_cast<std::size_t>(selected - program_.view().begin()))) {
        selected_response.reserve(frequencies.size());
        for (auto frequency : frequencies) {
            const auto response = selected->response_db(spec_, units::Frequency{frequency});
            selected_response.emplace_back(frequency,
                response.value_or(std::numeric_limits<double>::quiet_NaN()));
        }
    }
    graph_->set_selected_response(std::move(selected_response));
}

void EqualizerPanel::refresh_status()
{
    preamp_->setVisible(!equalizer_.workspace().preserve_volume);
    preamp_->setText(program_.enabled ? Text::tr("Automatic preamp: %1 dB")
                                            .arg(locale().toString(equalizer_.preamp(), 'f', 1))
                                      : Text::tr("EQ bypassed"));
    if (equalizer_.auditioning())
        status_->setText(
            Text::tr("Listening to this frequency range · Release to return to your EQ")
        );
    else if (spectrum_ && spectrum_->unavailable)
        status_->setText(Text::tr("Live spectrum is unavailable. Toggle it off and on to retry."));
    else if (freeze_->isChecked())
        status_->setText(Text::tr("Spectrum frozen. Playback and EQ editing continue."));
    else if (spectrum_enabled_->isChecked() &&
        (spectrum_stale_ || !spectrum_ || (!spectrum_->before && !spectrum_->after)))
        status_->setText(Text::tr("Waiting for audio…"));
    else if (spectrum_enabled_->isChecked())
        status_->setText(Text::tr("Before EQ: gray · After EQ: accent · Dashed: selected band"));
    else
        status_->setText(
            Text::tr("Solid: combined EQ · Dashed: selected band · Points: band gain")
        );
}

void EqualizerPanel::spectrum_subscription()
{
    const QSignalBlocker freeze_block{freeze_};
    freeze_->setChecked(false);
    spectrum_.reset();
    spectrum_stale_ = true;
    graph_->set_spectrum({}, {});
    freeze_->setEnabled(spectrum_enabled_->isChecked());

    if (!equalizer_.set_spectrum_enabled(isVisible() && spectrum_enabled_->isChecked())) {
        const QSignalBlocker block{spectrum_enabled_};
        spectrum_enabled_->setChecked(false);
        freeze_->setEnabled(false);
        status_->setText(Text::tr("Live spectrum could not be started."));
        return;
    }
    refresh_status();
}

void EqualizerPanel::poll()
{
    listening_->poll();
    presets_->poll();
    session_tools_->refresh_history();
    const auto gain = equalizer_.readings().comparison_gain;
    if (gain != comparison_gain_) {
        comparison_gain_ = gain;
        refresh_response();
    }
    if (listen_->isDown() && !equalizer_.auditioning())
        end_audition();
    if (equalizer_.program() != program_ || equalizer_.stream_spec() != spec_)
        synchronize();
    if (freeze_->isChecked() || !spectrum_enabled_->isChecked())
        return;
    const auto latest = equalizer_.spectrum();
    if (latest != spectrum_) {
        if (latest && spectrum_ && latest->discontinuity != spectrum_->discontinuity)
            graph_->set_spectrum({}, {});
        spectrum_ = latest;
        spectrum_stale_ = false;
        spectrum_clock_.restart();
        graph_->set_spectrum(spectrum_ ? spectrum_->before : nullptr,
            spectrum_ ? spectrum_->after : nullptr);
        refresh_status();
    }
    const auto tokens = PresentationTokens{}.equalizer;
    using Seconds = std::chrono::duration<double>;
    auto stale_after = Seconds{tokens.stale_spectrum_after};
    const double rate = spec_.sample_rate.hz();

    if (std::isfinite(rate) && rate > 0.0) {
        const Seconds hop{audio::SpectrumFeed::hop_frames / rate};
        stale_after = std::max(stale_after,
            hop * tokens.stale_spectrum_hops + Seconds{2 * tokens.refresh_interval});
    }

    if (spectrum_ && !spectrum_stale_ &&
        Seconds{std::chrono::milliseconds{spectrum_clock_.elapsed()}} > stale_after) {
        spectrum_stale_ = true;
        graph_->set_spectrum({}, {});
        refresh_status();
    }
}

} // namespace wiola::gui
