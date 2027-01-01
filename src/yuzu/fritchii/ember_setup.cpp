// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_setup.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <QApplication>
#include <QButtonGroup>
#include <QDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>
#include <QtConcurrent/QtConcurrentRun>

#ifdef _WIN32
#include <windows.h>
#endif

#include "common/logging.h"
#include "common/settings.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/util/vk.h"
#include "yuzu/fritchii/cache_cleanup.h"
#include "yuzu/fritchii/ember_adrenalin_read.h"
#include "yuzu/fritchii/max_resolution.h"
#include "yuzu/fritchii/occlusion_offer.h"

namespace EmberSetup {
namespace {

using Ember::Profile;

constexpr std::array Profiles{Profile::Recommended, Profile::BestPicture,
                              Profile::HighestFrameRate};

const char* ProfileName(Profile profile) {
    switch (profile) {
    case Profile::BestPicture:
        return "best picture";
    case Profile::HighestFrameRate:
        return "highest frame rate";
    default:
        return "recommended";
    }
}

/// Physical cores and the largest L3 cache; zeros when Windows doesn't say.
void ReadProcessor(Ember::Facts& facts) {
#ifdef _WIN32
    DWORD size = 0;
    GetLogicalProcessorInformationEx(RelationAll, nullptr, &size);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size == 0) {
        return;
    }
    std::vector<std::byte> buffer(size);
    if (!GetLogicalProcessorInformationEx(
            RelationAll,
            reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()), &size)) {
        return;
    }
    for (DWORD at = 0; at < size;) {
        const auto* const info =
            reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + at);
        if (info->Size == 0) {
            break;
        }
        if (info->Relationship == RelationProcessorCore) {
            ++facts.cores;
        } else if (info->Relationship == RelationCache && info->Cache.Level == 3) {
            facts.l3_bytes = std::max<u64>(facts.l3_bytes, info->Cache.CacheSize);
        }
        at += info->Size;
    }
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        facts.ram_bytes = memory.ullTotalPhys;
    }
#endif
}

qulonglong Gigabytes(u64 bytes) {
    return (bytes + (512ULL << 20)) >> 30;
}

/// "Graphics: ...", one line for each thing that is known.
QString Describe(const Ember::Facts& facts) {
    QStringList lines;
    const QString gpu = QString::fromStdString(facts.gpu_name).toHtmlEscaped();
    if (gpu.isEmpty()) {
        lines << QObject::tr("Graphics: not recognised");
    } else if (facts.discrete && facts.vram_bytes != 0) {
        lines << QObject::tr("Graphics: %1, %2 GB").arg(gpu).arg(Gigabytes(facts.vram_bytes));
    } else {
        lines << QObject::tr("Graphics: %1").arg(gpu);
    }
    if (facts.cores != 0) {
        lines << QObject::tr("Processor: %1 cores").arg(facts.cores);
    }
    if (facts.ram_bytes != 0) {
        lines << QObject::tr("Memory: %1 GB").arg(Gigabytes(facts.ram_bytes));
    }
    if (facts.display_height != 0) {
        lines << (facts.refresh_hz != 0 ? QObject::tr("Screen: %1p, %2 Hz")
                                              .arg(facts.display_height)
                                              .arg(facts.refresh_hz)
                                        : QObject::tr("Screen: %1p").arg(facts.display_height));
    }
    return lines.join(QStringLiteral("<br>"));
}

QString Reasons(const Ember::Plan& plan) {
    QStringList lines;
    for (const Ember::Reason& reason : plan.reasons) {
        lines << QStringLiteral("\u2022 ") +
                     QObject::tr(reason.text)
                         .replace(QStringLiteral("%1"), QString::number(reason.number));
    }
    return lines.join(QLatin1Char('\n'));
}

QLabel* Label(const QString& text, const char* object_name) {
    auto* label = new QLabel(text);
    label->setObjectName(QLatin1String(object_name));
    label->setWordWrap(true);
    return label;
}

// ---- AMD Software's settings

bool AsksDriver(const Ember::Facts& facts) {
#ifdef _WIN32
    return facts.vendor == Ember::Vendor::Amd && facts.amd_proprietary;
#else
    return false;
#endif
}

std::wstring ProgramName() {
    return QFileInfo(QCoreApplication::applicationFilePath()).fileName().toStdWString();
}

Ember::Adrenalin::State ReadDriver(const Ember::Facts& facts) {
    return AsksDriver(facts) ? Ember::Adrenalin::Read(ProgramName(), facts.gpu_name)
                             : Ember::Adrenalin::State{};
}

/// The settings as they are now, for the same questions a plan is asked.
Ember::Plan PlanInUse() {
    const auto& values = Settings::values;
    Ember::Plan plan;
    plan.anti_aliasing = values.oot_anti_aliasing.GetValue(true);
    plan.fps30 = values.oot_30fps.GetValue();
    plan.high_refresh = !plan.fps30 && values.oot_high_refresh.GetValue(true);
    plan.refresh_cap = values.oot_high_refresh_cap.GetValue(true);
    return plan;
}

QString Why(const Ember::Adrenalin::Advice& advice) {
    return QObject::tr(advice.why).replace(QStringLiteral("%1"), QString::number(advice.number));
}

/// The findings as rich text, one paragraph each.
QString DriverText(const std::vector<Ember::Adrenalin::Advice>& list, bool with_notes) {
    using Ember::Adrenalin::Weight;
    QStringList lines;
    for (const auto& advice : list) {
        const QString name = QObject::tr(advice.setting).toHtmlEscaped();
        const QString why = Why(advice).toHtmlEscaped();
        if (advice.weight == Weight::Fine) {
            if (with_notes) {
                lines << QObject::tr("%1: %2").arg(name, why);
            }
        } else {
            lines << QStringLiteral("<b>%1 \u2192 %2</b><br>%3")
                         .arg(name, QObject::tr(advice.want).toHtmlEscaped(), why);
        }
    }
    return lines.join(QStringLiteral("<br>"));
}

bool NeedsChange(const std::vector<Ember::Adrenalin::Advice>& list, bool must) {
    using Ember::Adrenalin::Weight;
    return std::ranges::any_of(list, [must](const auto& advice) {
        return advice.weight == Weight::Change || (!must && advice.weight == Weight::Better);
    });
}

/// The way to the settings of this program alone; other games keep theirs.
QString DriverPath(const Ember::Adrenalin::State& state) {
    const QString program = QString::fromStdWString(ProgramName());
    return state.own_entry
               ? QObject::tr("In AMD Software: Gaming > Games > the entry for %1. Your other games "
                             "keep their settings.")
                     .arg(program)
               : QObject::tr("In AMD Software: Gaming > Games > the three dots > Add A Game, and "
                             "choose %1 in Ember's folder. Then change it in that entry: your other "
                             "games keep their settings.")
                     .arg(program);
}

} // Anonymous namespace

bool Enabled() {
    return qgetenv("FRITCHII_EMBER_SETUP") != "0";
}

bool Due() {
    return Enabled() && (qgetenv("FRITCHII_EMBER_SETUP") == "ask" ||
                         UISettings::values.ember_setup.GetValue().empty());
}

void AskAgain() {
    UISettings::values.ember_setup.SetValue(std::string{});
}

Ember::Facts ReadFacts(const QWidget* window, const std::vector<VkDeviceInfo::Record>& records) {
    Ember::Facts facts;
    const size_t index = VkDeviceInfo::PickedIndex(
        records, Settings::values.vulkan_device.GetValue(true),
        Settings::values.vulkan_device_name.GetValue(true));
    if (index < records.size()) {
        const VkDeviceInfo::Record& card = records[index];
        facts.gpu_name = card.device_name.empty() ? card.name : card.device_name;
        const QString name = QString::fromStdString(facts.gpu_name);
        const auto has = [&name](const char* text) {
            return name.contains(QLatin1String(text), Qt::CaseInsensitive);
        };
        facts.vendor = card.nvidia                                       ? Ember::Vendor::Nvidia
                       : card.amd_proprietary || has("AMD") || has("Radeon") ? Ember::Vendor::Amd
                       : has("Intel")                                    ? Ember::Vendor::Intel
                                                                         : Ember::Vendor::Other;
        facts.discrete = card.device_type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        facts.integrated = card.device_type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        facts.amd_proprietary = card.amd_proprietary;
        facts.fsr4_capable = card.fsr4_capable;
        facts.vram_bytes = card.local_memory;
    }
    ReadProcessor(facts);
    const QScreen* screen = window != nullptr ? window->screen() : nullptr;
    if (screen == nullptr) {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen != nullptr) {
        const QSize size = screen->size(); // scaled; a screen on its side counts as upright
        facts.display_height = static_cast<u32>(
            std::lround(std::min(size.width(), size.height()) * screen->devicePixelRatio()));
        facts.refresh_hz = static_cast<u32>(std::lround(std::max(0.0, screen->refreshRate())));
    }
    return facts;
}

Answer Ask(QWidget* parent, const std::vector<VkDeviceInfo::Record>& records) {
    const Ember::Facts facts = ReadFacts(parent, records);
    Ember::Adrenalin::State driver = ReadDriver(facts);
    std::array<Ember::Plan, Profiles.size()> plans;
    const auto make_plans = [&] {
        std::ranges::transform(Profiles, plans.begin(), [&](Profile profile) {
            Ember::Plan plan = Ember::MakePlan(facts, profile);
            Ember::Adrenalin::Fit(plan, driver, facts);
            return plan;
        });
    };
    make_plans();

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("EmberSetup"));
    dialog.setWindowTitle(QObject::tr("Ember Auto Setup"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    dialog.setMinimumWidth(600);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(40, 34, 40, 30);
    layout->setSpacing(14);
    layout->addWidget(Label(QObject::tr("Set up Ocarina of Time for this PC"),
                            "FritchiiDialogTitle"));
    layout->addWidget(Label(Describe(facts), "FritchiiLead"));
    layout->addSpacing(6);

    // Three choices; the reasons of the picked one are below them.
    const std::array<QString, Profiles.size()> names{
        QObject::tr("Recommended: smooth first, then sharp"),
        QObject::tr("Best picture"),
        QObject::tr("Highest frame rate"),
    };
    auto* why = Label({}, "FritchiiLead");
    std::array<QRadioButton*, Profiles.size()> buttons{};
    auto* picture_group = new QButtonGroup(&dialog); // apart from the second question below
    const auto picked = [&buttons]() -> size_t {
        const auto it = std::ranges::find_if(
            buttons, [](const QRadioButton* button) { return button->isChecked(); });
        return it == buttons.end() ? 0 : static_cast<size_t>(it - buttons.begin());
    };
    // AMD Software's part, below the reasons. Empty on other PCs.
    auto* driver_box = new QWidget;
    auto* driver_title = Label({}, "FritchiiMaxResYours");
    auto* driver_text = Label({}, "FritchiiLead");
    auto* driver_open = new QPushButton(QObject::tr("Open AMD Software"));
    auto* driver_again = new QPushButton(QObject::tr("Check again"));
    const auto show = [&] {
        const Ember::Plan& plan = plans[picked()];
        why->setText(Reasons(plan));
        if (!AsksDriver(facts)) {
            driver_box->hide();
            return;
        }
        const auto advice = Ember::Adrenalin::Check(driver, plan, facts);
        const bool change = NeedsChange(advice, false);
        driver_title->setText(!driver.read ? QObject::tr("AMD Software could not be read")
                              : NeedsChange(advice, true)
                                  ? QObject::tr("AMD Software holds Ember back")
                              : change ? QObject::tr("AMD Software could suit Ember better")
                                       : QObject::tr("AMD Software: nothing to change"));
        QString text = DriverText(advice, true);
        if (!driver.read) {
            text = QObject::tr("Its settings for Ember are best left at their defaults, with Radeon "
                               "Chill and the frame rate limit off.");
        } else if (change) {
            text += QStringLiteral("<br>") + DriverPath(driver).toHtmlEscaped();
        }
        driver_text->setText(text);
        driver_text->setVisible(!text.isEmpty());
        driver_open->setVisible(change);
        driver_again->setVisible(change || !driver.read);
    };
    const auto label_buttons = [&] {
        for (size_t i = 0; i < Profiles.size(); ++i) {
            buttons[i]->setText(i != 0 && plans[i].SameSettings(plans[0])
                                    ? QObject::tr("%1 (the same on this PC)").arg(names[i])
                                    : names[i]);
        }
    };
    const auto read_again = [&] {
        driver = ReadDriver(facts);
        make_plans();
        label_buttons();
        show();
    };
    for (size_t i = 0; i < Profiles.size(); ++i) {
        buttons[i] = new QRadioButton;
        buttons[i]->setChecked(i == 0);
        QObject::connect(buttons[i], &QRadioButton::toggled, &dialog, [&show](bool on) {
            if (on) {
                show();
            }
        });
        picture_group->addButton(buttons[i]);
        layout->addWidget(buttons[i]);
    }
    layout->addSpacing(6);
    layout->addWidget(why);
    // As tall as the longest reasons, so the window does not jump.
    why->ensurePolished();
    int tallest = 0;
    for (const Ember::Plan& plan : plans) {
        why->setText(Reasons(plan));
        tallest = std::max(tallest, why->heightForWidth(520));
    }
    why->setMinimumHeight(tallest);
    why->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    auto* driver_layout = new QVBoxLayout(driver_box);
    driver_layout->setContentsMargins(0, 0, 0, 0);
    driver_layout->setSpacing(8);
    driver_text->setTextFormat(Qt::RichText);
    driver_layout->addWidget(driver_title);
    driver_layout->addWidget(driver_text);
    auto* driver_row = new QHBoxLayout;
    driver_row->setSpacing(10);
    driver_row->addWidget(driver_open);
    driver_row->addWidget(driver_again);
    driver_row->addStretch(1);
    driver_layout->addLayout(driver_row);
    layout->addWidget(driver_box);
    driver_open->setAutoDefault(false);
    driver_again->setAutoDefault(false);
    label_buttons();
    show();
    QObject::connect(driver_again, &QPushButton::clicked, &dialog, read_again);
    // Back from AMD Software: look again without being asked.
    bool away = false;
    QObject::connect(driver_open, &QPushButton::clicked, &dialog, [&away] {
        away = Ember::Adrenalin::OpenSoftware();
    });
    QObject::connect(qApp, &QGuiApplication::applicationStateChanged, &dialog,
                     [&away, &read_again](Qt::ApplicationState state) {
                         if (away && state == Qt::ApplicationActive) {
                             read_again();
                         }
                     });
#if defined(_WIN32) || defined(EMBER_MOUSE_X11)
    layout->addWidget(Label(QObject::tr("How do you play?"), "FritchiiLead"));
    auto* play_group = new QButtonGroup(&dialog);
    auto* controller = new QRadioButton(QObject::tr("Controller"));
    auto* mouse = new QRadioButton(QObject::tr("Mouse and keyboard (Ember's key layout; your "
                                               "bindings are kept and can be restored)"));
    (Settings::values.mouse_play.GetValue() ? mouse : controller)->setChecked(true);
    play_group->addButton(controller);
    play_group->addButton(mouse);
    layout->addWidget(controller);
    layout->addWidget(mouse);
    layout->addSpacing(6);
#endif
    layout->addWidget(Label(QObject::tr("Your current settings are saved first: Settings > "
                                        "General > Restore Settings brings them back. This "
                                        "window is in the Tools menu."),
                            "FritchiiLead"));
    layout->addSpacing(14);

    auto* row = new QHBoxLayout;
    row->setSpacing(10);
    auto* myself = new QPushButton(QObject::tr("Let me choose myself"));
    myself->setAutoDefault(false);
    auto* use = new QPushButton(QObject::tr("Use these settings"));
    use->setDefault(true); // the filled button (style.qss, QPushButton:default)
    Answer answer;
    QObject::connect(myself, &QPushButton::clicked, &dialog, [&answer, &dialog] {
        answer.choose_myself = true;
        dialog.reject();
    });
    QObject::connect(use, &QPushButton::clicked, &dialog, [&] {
        // Something in AMD Software still holds this choice back: ask once more, with the way out.
        const auto advice = Ember::Adrenalin::Check(driver, plans[picked()], facts);
        if (NeedsChange(advice, true)) {
            QMessageBox box(&dialog);
            box.setIcon(QMessageBox::Warning);
            box.setWindowTitle(QObject::tr("AMD Software holds Ember back"));
            box.setTextFormat(Qt::RichText);
            box.setText(DriverText(advice, false));
            box.setInformativeText(DriverPath(driver).toHtmlEscaped());
            auto* const open =
                box.addButton(QObject::tr("Change it now"), QMessageBox::RejectRole);
            box.addButton(QObject::tr("Use these settings anyway"), QMessageBox::AcceptRole);
            box.setDefaultButton(open);
            box.exec();
            if (box.clickedButton() == open || box.clickedButton() == nullptr) {
                away = Ember::Adrenalin::OpenSoftware();
                return;
            }
        }
        // Told, and decided: the next launch does not repeat it.
        UISettings::values.ember_driver_told.SetValue(Ember::Adrenalin::Signature(advice));
        dialog.accept();
    });
    row->addWidget(myself);
    row->addStretch(1);
    row->addWidget(use);
    layout->addLayout(row);

    if (dialog.exec() == QDialog::Accepted) {
        answer.plan = plans[picked()];
#if defined(_WIN32) || defined(EMBER_MOUSE_X11)
        answer.mouse_and_keyboard = mouse->isChecked();
#endif
    }
    LOG_INFO(Frontend, "Ember Auto Setup: {} on {}, {} MiB, {} cores, {} lines at {} Hz",
             answer.plan ? ProfileName(answer.plan->profile) : "settings kept",
             facts.gpu_name.empty() ? "an unknown card" : facts.gpu_name, facts.vram_bytes >> 20,
             facts.cores, facts.display_height, facts.refresh_hz);
    return answer;
}

void WatchDriver(QWidget* parent, const std::vector<VkDeviceInfo::Record>& records,
                 std::function<bool()> may_ask, std::function<void()> run_setup,
                 std::function<void()> save) {
    const Ember::Facts facts = ReadFacts(parent, records);
    if (!Enabled() || !AsksDriver(facts)) {
        return;
    }
    auto* const watcher = new QFutureWatcher<Ember::Adrenalin::State>(parent);
    QObject::connect(
        watcher, &QFutureWatcherBase::finished, parent,
        [parent, watcher, facts, may_ask = std::move(may_ask), run_setup = std::move(run_setup),
         save = std::move(save)] {
            watcher->deleteLater();
            const Ember::Adrenalin::State driver = watcher->result();
            const auto advice = Ember::Adrenalin::Check(driver, PlanInUse(), facts);
            const std::string signature = Ember::Adrenalin::Signature(advice);
            auto& told = UISettings::values.ember_driver_told;
            // Not over a game or another window; and the same thing only once.
            if (!driver.read || signature == told.GetValue() ||
                QApplication::activeModalWidget() != nullptr || !parent->isActiveWindow() ||
                !may_ask()) {
                return;
            }
            told.SetValue(signature);
            save();
            if (signature.empty()) {
                return; // repaired: a later relapse is said again
            }
            QMessageBox box(parent);
            box.setIcon(QMessageBox::Warning);
            box.setWindowTitle(QObject::tr("AMD Software holds Ember back"));
            box.setTextFormat(Qt::RichText);
            box.setText(DriverText(advice, false));
            box.setInformativeText(DriverPath(driver).toHtmlEscaped());
            auto* const setup =
                box.addButton(QObject::tr("Open Auto Setup"), QMessageBox::AcceptRole);
            box.addButton(QObject::tr("Leave it"), QMessageBox::RejectRole);
            box.setDefaultButton(setup);
            box.exec();
            if (box.clickedButton() == setup) {
                run_setup();
            }
        });
    watcher->setFuture(QtConcurrent::run([facts] { return ReadDriver(facts); }));
}

void Apply(const Ember::Plan& plan) {
    auto& values = Settings::values;
    FritchiiMaxResolution::Save(plan.max_resolution);
    values.oot_anti_aliasing.SetValue(plan.anti_aliasing);
    values.oot_render_height.SetValue(plan.render_height);
    values.oot_upscale_output.SetValue(plan.output_height);
    values.oot_30fps.SetValue(plan.fps30);
    values.oot_high_refresh.SetValue(plan.high_refresh);
    values.oot_high_refresh_cap.SetValue(plan.refresh_cap);
    values.occlusion_speedup.SetValue(plan.occlusion);
    values.max_anisotropy.SetValue(plan.anisotropy);
}

void MarkAnswered(const Answer& answer) {
    auto& ui = UISettings::values;
    ui.ember_setup.SetValue(answer.plan ? std::string{ProfileName(answer.plan->profile)}
                                        : std::string{"own settings"});
    // The questions this one replaces.
    Settings::values.oot_fps_asked.SetValue(true);
    ui.fritchii_maxres_asked.SetValue(FritchiiCacheCleanup::MajorVersion());
    if (!FritchiiOcclusionOffer::Answered()) {
        ui.fritchii_occl_offer.SetValue("answered by Ember Auto Setup");
    }
}

} // namespace EmberSetup
