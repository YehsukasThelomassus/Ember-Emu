// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_adaptive.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>

#include <fmt/format.h>

#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "common/frame_budget.h"
#include "common/frame_samples.h"
#include "common/fs/atomic_file.h"
#include "common/fs/file.h"
#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/mouse_play.h"
#include "common/settings.h"
#include "core/core.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/qt_common.h"
#include "qt_common/util/vk.h"
#include "video_core/gpu.h"
#include "video_core/shader_notify.h"
#include "yuzu/fritchii/ember_history_window.h"
#include "yuzu/fritchii/ember_report_window.h"
#include "yuzu/fritchii/ember_settings.h"
#include "yuzu/fritchii/ember_setup.h"
#include "yuzu/fritchii/ember_tuning.h"
#include "yuzu/fritchii/max_resolution.h"
#include "yuzu/fritchii/perf_overlay.h"

namespace EmberAdaptive {
namespace {

using Clock = std::chrono::steady_clock;
using Ember::Decision;
using Ember::History;
using Ember::Picture;
using Ember::Rung;
using Ember::Step;

constexpr const char* Automatic = "auto";
constexpr const char* Off = "off";

/// What the running game was started with, and its clean play.
struct Running {
    bool on{};
    Picture picture;
    Rung rung{};
    std::string key;
    Ember::Collector collector;
    Clock::time_point last;
    u32 tick{};
    u64 gpu_ns{};
    Clock::time_point gpu_since;
    Common::FrameBudget::ThreadMarks threads;
    std::vector<u32> gaps;
    std::vector<Common::FrameSamples::Slow> slow;
    Ember::InputWatch input;
    Ember::PlayReport start;              ///< when, the goal and the settings of this part
    std::vector<Ember::PlayReport> parts; ///< ended by a switch of 60 / 30 and the like
    bool playtest_done{};
};
Running g_run;

bool Wanted() {
    return qgetenv("FRITCHII_EMBER_TUNING") != "0" &&
           UISettings::values.ember_tuning.GetValue() != Off;
}

/// The performance report and the overlay's 1% low read the same play.
bool Measuring() {
    return Wanted() || EmberReport::Wanted() ||
           (UISettings::values.show_perf_overlay.GetValue() &&
            UISettings::values.perf_overlay_low.GetValue());
}

double Seconds(Clock::duration time) {
    return std::chrono::duration<double>(time).count();
}

std::filesystem::path HistoryPath() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "ember-tuning.ini";
}

History Load() {
    return Ember::Parse(
        Common::FS::ReadStringFromFile(HistoryPath(), Common::FS::FileType::BinaryFile));
}

void Store(const History& history) {
    if (!Common::FS::ReplaceFileContents(HistoryPath(), Ember::Serialize(history))) {
        LOG_WARNING(Frontend, "Ember Adaptive Tuning: the results could not be saved");
    }
}

bool Dlss(const std::vector<VkDeviceInfo::Record>& records) {
    const size_t index = VkDeviceInfo::PickedIndex(
        records, Settings::values.vulkan_device.GetValue(true),
        Settings::values.vulkan_device_name.GetValue(true));
    return Settings::values.nvidia_dlss.GetValue() && index < records.size() &&
           VkDeviceInfo::RunsDlss(records[index]);
}

/// The saved settings a step changes.
Picture Saved() {
    const auto& values = Settings::values;
    return {.max_resolution = FritchiiMaxResolution::Saved(),
            .anti_aliasing = values.oot_anti_aliasing.GetValue(),
            .render_height = values.oot_render_height.GetValue(),
            .output_height = values.oot_upscale_output.GetValue(),
            .fps30 = values.oot_30fps.GetValue()};
}

void Apply(const Picture& picture) {
    EmberHistory::NextIs(Ember::SettingsHistory::By::AdaptiveTuning);
    auto& values = Settings::values;
    FritchiiMaxResolution::Save(picture.max_resolution);
    values.oot_anti_aliasing.SetValue(picture.anti_aliasing);
    values.oot_render_height.SetValue(picture.render_height);
    values.oot_upscale_output.SetValue(picture.output_height);
    values.oot_30fps.SetValue(picture.fps30);
}

Rung SavedRung(const Picture& picture, bool dlss) {
    // A resolution scale, a test switch or a DLSS quality's own height: the player's own mix.
    if (Settings::values.resolution_setup.GetValue() != Settings::ResolutionSetup::Res1X ||
        Settings::OcarinaMaxResolutionOn() != picture.max_resolution ||
        (picture.max_resolution && picture.render_height == 0 &&
         Settings::OcarinaRenderHeight().has_value())) {
        return Rung::None;
    }
    return Ember::RungOf(picture, dlss, Settings::IsDockedMode());
}

/// The settings that can change while the game runs.
std::string LiveKey() {
    const auto& values = Settings::values;
    return fmt::format("fps30={},high={},cap={},docked={}", values.oot_30fps.GetValue(),
                       values.oot_high_refresh.GetValue(),
                       static_cast<u32>(values.oot_high_refresh_cap.GetValue()),
                       Settings::IsDockedMode());
}

/// Every setting that moves the measurements, so only like is compared with like.
std::string Key(const Picture& picture, bool dlss) {
    return fmt::format("max={},aa={},height={},out={},dlss={},occl={},", picture.max_resolution,
                       static_cast<u32>(picture.anti_aliasing), picture.render_height,
                       picture.output_height, dlss,
                       static_cast<u32>(Settings::values.occlusion_speedup.GetValue())) +
           LiveKey();
}

/// The frame time a step up is measured against: the high refresh cap's, else 60 or 30 FPS.
double WantedMs(u32 refresh_hz) {
    const auto& values = Settings::values;
    if (values.oot_30fps.GetValue()) {
        return 1000.0 / 30;
    }
    if (!values.oot_high_refresh.GetValue()) {
        return 1000.0 / 60;
    }
    const auto at = [](u32 hz) { return 1000.0 / std::max(hz, 60U); };
    switch (values.oot_high_refresh_cap.GetValue()) {
    case Settings::OotRefreshCap::Hz90:
        return at(90);
    case Settings::OotRefreshCap::Hz120:
        return at(120);
    case Settings::OotRefreshCap::Hz144:
        return at(144);
    case Settings::OotRefreshCap::Hz165:
        return at(165);
    case Settings::OotRefreshCap::Display:
        return at(refresh_hz);
    default:
        return 0; // no cap: never "enough" for a step up
    }
}

double Now() {
    return Seconds(Clock::now().time_since_epoch());
}

/// Everything the player holds right now as one number, 0 = nothing. It is only compared with the
/// last one: which buttons they were is not kept, logged or stored.
u64 HeldInput() {
    constexpr s32 StickUsed = 0x7fff / 4;
    u64 state = 0;
    const auto mix = [&state](u64 value) { state = (state ^ value) * 0x100000001b3ULL + 1; };
    for (const auto id : {Core::HID::NpadIdType::Player1, Core::HID::NpadIdType::Handheld}) {
        const auto* const controller = QtCommon::system->HIDCore().GetEmulatedController(id);
        if (controller == nullptr) {
            continue;
        }
        const u64 buttons = static_cast<u64>(controller->GetNpadButtons().raw);
        if (buttons != 0) {
            mix(buttons);
        }
        const auto sticks = controller->GetSticks();
        for (const auto& stick : {sticks.left, sticks.right}) {
            if (std::abs(stick.x) > StickUsed || std::abs(stick.y) > StickUsed) {
                mix(static_cast<u64>(static_cast<u32>(stick.x)) << 32 | static_cast<u32>(stick.y));
            }
        }
    }
    // Looking around with the mouse alone is play too.
    static u32 last_moves = 0;
    if (const u32 moves = Common::MousePlay::MoveCount(); moves != std::exchange(last_moves, moves)) {
        mix(moves);
    }
    return state;
}

/// Looks at the controller 20 times a second while the game is measured: the status bar's half
/// second would miss short presses.
QTimer& InputTimer() {
    static QTimer* const timer = [] {
        auto* made = new QTimer(qApp);
        made->setInterval(50);
        QObject::connect(made, &QTimer::timeout, made, [] {
            if (g_run.on && QtCommon::system != nullptr && QtCommon::system->IsPoweredOn()) {
                g_run.input.Note(Now(), HeldInput());
            }
        });
        return made;
    }();
    return *timer;
}

int PlaytestSeconds() {
    static const int seconds =
        std::clamp(qEnvironmentVariableIntValue("FRITCHII_EMBER_PLAYTEST"), 0, 120) * 60;
    return seconds;
}

void StopMeasuring() {
    InputTimer().stop();
    Common::FrameSamples::g_presents.SetWanted(false);
    Common::FrameBudget::SetSampled(false);
}

Ember::PlayReport PartStart(const QWidget* window,
                            const std::vector<VkDeviceInfo::Record>& records) {
    Ember::PlayReport start;
    start.when = QDateTime::currentSecsSinceEpoch();
    start.goal_ms = WantedMs(EmberSetup::ReadFacts(window, records).refresh_hz);
    start.settings = EmberSettings::Picture();
    return start;
}

void EndPart(Running& run) {
    Ember::PlayReport report = run.collector.Report(run.start.goal_ms);
    report.when = run.start.when;
    report.settings = std::move(run.start.settings);
    run.parts.push_back(std::move(report));
}

Decision DecideNow(const History& history, const Ember::Facts& facts) {
    return Ember::Decide(history, {.display_height = facts.display_height,
                                   .vram_bytes = facts.vram_bytes});
}

Picture AfterStep(const Decision& decision, const Picture& now, bool dlss, u32 display_height) {
    if (decision.step == Step::Thirty) {
        Picture picture = now;
        picture.fps30 = true;
        return picture;
    }
    return Ember::MoveTo(now, decision.to, dlss, display_height);
}

Ember::Change MakeChange(const Decision& decision, const Picture& before, const Picture& after,
                         bool automatic) {
    return {.when = QDateTime::currentSecsSinceEpoch(),
            .decision = decision,
            .before = before,
            .after = after,
            .automatic = automatic,
            .shown = !automatic};
}

QString RungText(Rung rung) {
    return rung == Rung::Dynamic
               ? QObject::tr("the game's own size")
               : QString::fromLatin1(Ember::RungName(rung));
}

QString StepText(const Decision& decision) {
    switch (decision.step) {
    case Step::Down:
        return QObject::tr("Draw the game at %1 instead of %2, for smoother play.")
            .arg(RungText(decision.to), RungText(decision.from));
    case Step::Up:
        return QObject::tr("Draw the game at %1 instead of %2, for a sharper picture.")
            .arg(RungText(decision.to), RungText(decision.from));
    case Step::Thirty:
        return QObject::tr("Play at a steady 30 FPS. The game keeps its normal speed.");
    default:
        return {};
    }
}

QString WhyText(const Decision& decision) {
    if (decision.step == Step::Thirty) {
        return QObject::tr("In your last sessions the game stayed far below 60 FPS.");
    }
    switch (decision.why) {
    case Ember::Verdict::SlowGpu:
        return QObject::tr("In your last sessions the graphics card could not keep up.");
    case Ember::Verdict::SlowMemory:
        return QObject::tr("In your last sessions the graphics card ran out of memory.");
    case Ember::Verdict::Headroom:
        return QObject::tr("In your last sessions the graphics card had plenty to spare.");
    default:
        return {};
    }
}

QString ResultText(const Ember::Session& session) {
    const auto fps = [](double ms) { return ms > 0 ? std::lround(1000.0 / ms) : 0L; };
    QString text = QObject::tr("Last session, %1 minutes counted: usually %2 FPS, at least %3 FPS "
                               "in 99 of 100 frames.")
                       .arg(std::lround(session.clean_seconds / 60))
                       .arg(fps(session.p50_ms))
                       .arg(fps(session.p99_ms));
    if (session.gpu_busy >= 0) {
        text += QLatin1Char(' ') + QObject::tr("The graphics card was %1% busy.")
                                       .arg(std::lround(session.gpu_busy * 100));
    }
    return text;
}

QLabel* Label(const QString& text, const char* object_name) {
    auto* label = new QLabel(text);
    label->setObjectName(QLatin1String(object_name));
    label->setWordWrap(true);
    return label;
}

/// A window in the look of its neighbours, the lines under its title already in it.
QVBoxLayout* Fill(QDialog& dialog, const QString& title, const QStringList& lines) {
    dialog.setObjectName(QStringLiteral("EmberTuning"));
    dialog.setWindowTitle(QObject::tr("Ember Adaptive Tuning"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.setMinimumWidth(560);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(40, 34, 40, 30);
    layout->setSpacing(14);
    layout->addWidget(Label(title, "FritchiiDialogTitle"));
    for (const QString& line : lines) {
        if (!line.isEmpty()) {
            layout->addWidget(Label(line, "FritchiiLead"));
        }
    }
    return layout;
}

enum class Reply { Yes, No, Closed };

/// Two buttons, `yes` the filled one.
Reply Ask(QWidget* parent, const QString& title, const QStringList& lines, const QString& yes,
         const QString& no) {
    QDialog dialog(parent);
    QVBoxLayout* const layout = Fill(dialog, title, lines);
    layout->addSpacing(14);
    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    row->addStretch(1);
    auto* no_button = new QPushButton(no);
    no_button->setAutoDefault(false);
    auto* yes_button = new QPushButton(yes);
    yes_button->setDefault(true);
    Reply reply = Reply::Closed;
    QObject::connect(no_button, &QPushButton::clicked, &dialog, [&reply, &dialog] {
        reply = Reply::No;
        dialog.reject();
    });
    QObject::connect(yes_button, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(no_button);
    row->addWidget(yes_button);
    layout->addLayout(row);
    return dialog.exec() == QDialog::Accepted ? Reply::Yes : reply;
}

/// Puts back what the last step changed, if nothing changed it since.
bool Undo(History& history) {
    const Ember::Change* const change = history.Undoable(Saved());
    if (change == nullptr) {
        return false;
    }
    Apply(change->before);
    LOG_INFO(Frontend, "Ember Adaptive Tuning: the step from {} to {} was undone",
             Ember::RungName(change->decision.from), Ember::RungName(change->decision.to));
    history.Undone();
    return true;
}

} // Anonymous namespace

void Tick(const QWidget* window, const std::vector<VkDeviceInfo::Record>& records,
          int shaders_building) {
    if (!Measuring()) {
        if (std::exchange(g_run.on, false)) {
            StopMeasuring();
        }
        return;
    }
    const auto now = Clock::now();
    auto& presents = Common::FrameSamples::g_presents;
    if (!g_run.on) {
        g_run = Running{};
        g_run.on = true;
        g_run.picture = Saved();
        const bool dlss = Dlss(records);
        g_run.rung = SavedRung(g_run.picture, dlss);
        g_run.key = Key(g_run.picture, dlss);
        g_run.start = PartStart(window, records);
        g_run.last = now;
        g_run.input.Start(Now());
        InputTimer().start();
        presents.SetWanted(true);
        static_cast<void>(presents.Drain(g_run.gaps, &g_run.slow));
        return;
    }
    if (!g_run.key.ends_with(LiveKey())) {
        // 60 / 30, high refresh or docked switched while playing: measured from here on.
        const size_t live = g_run.key.find("fps30=");
        g_run.key = g_run.key.substr(0, live) + LiveKey();
        EndPart(g_run);
        g_run.start = PartStart(window, records);
        g_run.collector.Reset();
        g_run.tick = 0;
        g_run.rung = SavedRung(g_run.picture, Dlss(records));
    }
    const u32 height = g_run.rung == Rung::P720 ? 720 : g_run.rung == Rung::P1080 ? 1080 : 0;
    if (height != 0 && Settings::AppliedOcarinaRenderHeight() != height) {
        g_run.rung = Rung::None; // the game does not draw at that size (a mod, another version)
    }

    Ember::Tick tick;
    tick.seconds = Seconds(now - g_run.last);
    g_run.last = now;
    tick.lost = !presents.Drain(g_run.gaps, &g_run.slow);
    tick.paused = QtCommon::system->IsPaused();
    const auto& notify = QtCommon::system->GPU().ShaderNotify();
    // A warm-up may have work left for the whole session, but builds only when it may.
    tick.shaders = shaders_building > 0 || notify.PrecompilePending() ||
                   (notify.WarmActive() &&
                    (notify.WarmMayBuild() || notify.GetWarmProgress().kind == 3));
    tick.idle_seconds = g_run.input.IdleSeconds(Now());
    tick.odd_speed = !Settings::SpeedLimitEnabled() || Settings::SpeedLimit() != 100;

    // The card and the threads are timed for a part of each block only: on in its first tick, read from the second
    // to the fourth, so that submissions under way at both ends even out.
    namespace Budget = Common::FrameBudget;
    switch (g_run.tick++ % Ember::Collector::BlockTicks) {
    case 0:
        Budget::SetSampled(true);
        break;
    case 1:
        g_run.gpu_ns = Budget::GpuBusyNs();
        g_run.gpu_since = now;
        static_cast<void>(Budget::BusiestThread(g_run.threads));
        break;
    case 3: {
        const u64 busy = Budget::GpuBusyNs() - g_run.gpu_ns;
        const double wall = Seconds(now - g_run.gpu_since) * 1e9;
        if (busy != 0 && wall > 0) {
            tick.gpu_busy = std::min(1.0, static_cast<double>(busy) / wall);
        }
        tick.cpu_busy = Budget::BusiestThread(g_run.threads);
        Budget::SetSampled(false);
#ifdef _WIN32
        double used = 0;
        double left = 0;
        if (FritchiiUi::QueryVideoMemory(used, left)) {
            tick.vram_left_gb = left;
            tick.vram_total_gb = used + left;
        }
#endif
        break;
    }
    default:
        break;
    }
    g_run.collector.Add(tick, g_run.gaps, g_run.slow);

    if (PlaytestSeconds() != 0 && !g_run.playtest_done &&
        g_run.collector.ActiveSeconds() >= PlaytestSeconds()) {
        g_run.playtest_done = true;
        LOG_INFO(Frontend, "Ember playtest: {} s of active play reached", PlaytestSeconds());
        for (const int at : {0, 700, 1400}) {
            QTimer::singleShot(at, qApp, [] { QApplication::beep(); });
        }
    }
}

QString PlaytestText() {
    if (PlaytestSeconds() == 0 || !g_run.on) {
        return {};
    }
    if (g_run.playtest_done) {
        return QObject::tr("Playtest: done, you can exit the game");
    }
    const auto clock = [](int seconds) {
        return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
    };
    return QObject::tr("Playtest: %1 of %2 played")
        .arg(clock(static_cast<int>(g_run.collector.ActiveSeconds())), clock(PlaytestSeconds()));
}

LiveResult Live() {
    if (!g_run.on) {
        return {};
    }
    const double low_ms = g_run.collector.LowSoFarMs();
    return {.on = true,
            .low_fps = low_ms > 0 ? 1000.0 / low_ms : 0,
            .state = g_run.collector.State()};
}

bool GameStopped(const QWidget* window, const std::vector<VkDeviceInfo::Record>& records) {
    if (!std::exchange(g_run.on, false)) {
        return false;
    }
    StopMeasuring();
    Running run = std::exchange(g_run, Running{});
    EndPart(run);
    EmberReport::Keep(std::move(run.parts));
    if (!Wanted()) {
        return false;
    }
    const Ember::Facts facts = EmberSetup::ReadFacts(window, records);
    Ember::Session session = run.collector.Finish();
    session.rung = run.rung;
    session.key = run.key;
    session.target_ms = run.key.find("fps30=true") != std::string::npos ? 1000.0 / 30 : 1000.0 / 60;
    session.wanted_ms = WantedMs(facts.refresh_hz);
    LOG_INFO(Frontend,
             "Ember Adaptive Tuning: {} ({}), {:.0f} of {:.0f} s counted, {:.0f} s left alone, {:.0f} s "
             "in menus, {:.0f} s built shaders, "
             "{} frames, median {:.2f} ms, 99% {:.2f} ms, GPU busy {:.2f}: {}",
             Ember::RungName(session.rung), session.key, session.clean_seconds,
             session.played_seconds, session.still_seconds, session.menu_seconds,
             session.shader_seconds, session.frames, session.p50_ms,
             session.p99_ms, session.gpu_busy, Ember::VerdictName(Ember::Judge(session)));

    History history = Load();
    history.SetMachine(fmt::format("{}, {} lines", facts.gpu_name, facts.display_height));
    if (!history.Add(session)) {
        // Too short, mostly shader building, or the player's own mix: nothing new to go by.
        Store(history);
        return false;
    }
    history.waiting.reset();
    const Picture now = Saved();
    const bool dlss = Dlss(records);
    bool changed = false;
    // Settings changed since the game started (they wait for its next start): measure those first.
    if (Key(now, dlss) == run.key) {
        const Decision decision = DecideNow(history, facts);
        if (decision.step != Step::None) {
            // 30 FPS changes how the game feels: always the player's choice.
            if (UISettings::values.ember_tuning.GetValue() == Automatic &&
                decision.step != Step::Thirty) {
                const Picture after = AfterStep(decision, now, dlss, facts.display_height);
                Apply(after);
                history.Took(MakeChange(decision, now, after, true));
                changed = true;
            } else {
                history.waiting = decision;
            }
            LOG_INFO(Frontend, "Ember Adaptive Tuning: {} {} -> {} ({})",
                     changed ? "changed" : "suggests", Ember::RungName(decision.from),
                     decision.step == Step::Thirty ? "30 FPS" : Ember::RungName(decision.to),
                     Ember::VerdictName(decision.why));
        }
    }
    Store(history);
    return changed;
}

bool OfferOnce(QWidget* parent, const std::vector<VkDeviceInfo::Record>& records) {
    if (qgetenv("FRITCHII_EMBER_TUNING") == "0" || QApplication::activeModalWidget() != nullptr) {
        return false;
    }
    History history = Load();
    if (!history.changes.empty() && history.changes.back().automatic &&
        !history.changes.back().shown && !history.changes.back().undone) {
        const Decision step = history.changes.back().decision;
        const bool can_undo = history.Undoable(Saved()) != nullptr;
        history.changes.back().shown = true;
        const Reply reply =
            Ask(parent, QObject::tr("Ember changed the picture size"),
                {WhyText(step), StepText(step), QObject::tr("It is on when the game starts next.")},
                QObject::tr("OK"), can_undo ? QObject::tr("Undo") : QObject::tr("Close"));
        const bool undone = reply == Reply::No && can_undo && Undo(history);
        Store(history);
        return undone;
    }
    if (!history.waiting || !Wanted()) {
        return false;
    }
    const Decision step = *history.waiting;
    history.waiting.reset();
    const Picture now = Saved();
    const bool dlss = Dlss(records);
    if (SavedRung(now, dlss) != step.from || (step.step == Step::Thirty && now.fps30)) {
        Store(history); // the player changed the settings since
        return false;
    }
    const Reply reply = Ask(parent, QObject::tr("A better fit for this PC?"),
                            {WhyText(step), StepText(step),
                             QObject::tr("You can undo it in Tools > Ember Adaptive Tuning.")},
                            QObject::tr("Change it"), QObject::tr("Keep it as it is"));
    if (reply == Reply::Closed) {
        return false; // no answer: the next calm moment asks
    }
    const bool yes = reply == Reply::Yes;
    if (yes) {
        const Picture after = AfterStep(step, now, dlss,
                                        EmberSetup::ReadFacts(parent, records).display_height);
        Apply(after);
        history.Took(MakeChange(step, now, after, false));
    } else {
        history.Block(step); // not asked again until Auto Setup runs
    }
    LOG_INFO(Frontend, "Ember Adaptive Tuning: the suggestion was {}", yes ? "taken" : "declined");
    Store(history);
    return yes;
}

bool ShowWindow(QWidget* parent, bool game_running) {
    History history = Load();
    auto& mode = UISettings::values.ember_tuning;

    QDialog dialog(parent);
    QVBoxLayout* const layout =
        Fill(dialog, QObject::tr("Ember Adaptive Tuning"),
             {QObject::tr("While you play Ocarina of Time, Ember measures how smoothly it runs. "
                          "Afterwards it may suggest a smaller or a larger picture. Nothing "
                          "changes while you play, and the results stay on this PC.")});
    auto* choice = new QComboBox;
    choice->addItem(QObject::tr("Suggest changes, I decide"), QString{});
    choice->addItem(QObject::tr("Change the picture size by itself"),
                    QString::fromLatin1(Automatic));
    choice->addItem(QObject::tr("Off"), QString::fromLatin1(Off));
    choice->setCurrentIndex(
        std::max(0, choice->findData(QString::fromStdString(mode.GetValue()))));
    layout->addWidget(choice);
    layout->addWidget(Label(history.sessions.empty()
                                ? QObject::tr("No results yet for the current settings. They need "
                                              "a few longer sessions.")
                                : ResultText(history.sessions.back()),
                            "FritchiiLead"));

    bool undone = false;
    if (!history.changes.empty()) {
        const Ember::Change& last = history.changes.back();
        const QString when =
            QLocale().toString(QDateTime::fromSecsSinceEpoch(last.when), QLocale::ShortFormat);
        auto* text = Label(QObject::tr("Last change, %1: %2").arg(when, StepText(last.decision)),
                           "FritchiiLead");
        layout->addWidget(text);
        auto* undo = new QPushButton(QObject::tr("Undo this change"));
        undo->setAutoDefault(false);
        undo->setEnabled(!game_running && history.Undoable(Saved()) != nullptr);
        if (last.undone) {
            undo->setText(QObject::tr("Undone"));
        } else if (game_running) {
            undo->setToolTip(QObject::tr("Stop the game first."));
        } else if (!undo->isEnabled()) {
            undo->setToolTip(QObject::tr("The picture settings were changed since."));
        }
        QObject::connect(undo, &QPushButton::clicked, &dialog, [&history, &undone, undo] {
            if (Undo(history)) {
                Store(history);
                undone = true;
            }
            undo->setEnabled(false);
            undo->setText(QObject::tr("Undone"));
        });
        auto* undo_row = new QHBoxLayout;
        undo_row->addWidget(undo);
        undo_row->addStretch(1);
        layout->addLayout(undo_row);
    }
    layout->addSpacing(14);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    auto* close = new QPushButton(QObject::tr("OK"));
    close->setDefault(true);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(close);
    layout->addLayout(row);

    const bool accepted = dialog.exec() == QDialog::Accepted;
    const std::string picked = choice->currentData().toString().toStdString();
    const bool switched = accepted && picked != mode.GetValue();
    if (switched) {
        mode.SetValue(picked);
        LOG_INFO(Frontend, "Ember Adaptive Tuning: {}", picked.empty() ? "suggest" : picked);
    }
    return undone || switched;
}

QString StatusText() {
    if (!Wanted()) {
        return QObject::tr("Measuring is off.");
    }
    const History history = Load();
    if (history.sessions.empty()) {
        return QObject::tr("Measures while you play and suggests what would help.");
    }
    const Ember::Session& last = history.sessions.back();
    if (last.mean_ms <= 0 || last.p99_ms <= 0) {
        return QObject::tr("Measures while you play and suggests what would help.");
    }
    return QObject::tr("Last time: %1 FPS, slowest 1% at %2")
        .arg(std::lround(1000.0 / last.mean_ms))
        .arg(std::lround(1000.0 / last.p99_ms));
}

void StartOver() {
    History history = Load();
    history.StartOver();
    Store(history);
}

} // namespace EmberAdaptive
