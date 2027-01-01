// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_setup.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <QButtonGroup>
#include <QDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#endif

#include "common/logging.h"
#include "common/settings.h"
#include "qt_common/config/uisettings.h"
#include "qt_common/util/vk.h"
#include "yuzu/fritchii/cache_cleanup.h"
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
    std::array<Ember::Plan, Profiles.size()> plans;
    std::ranges::transform(Profiles, plans.begin(), [&facts](Profile profile) {
        return Ember::MakePlan(facts, profile);
    });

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
    for (size_t i = 0; i < Profiles.size(); ++i) {
        QString name = names[i];
        if (i != 0 && plans[i].SameSettings(plans[0])) {
            name = QObject::tr("%1 (the same on this PC)").arg(name);
        }
        buttons[i] = new QRadioButton(name);
        buttons[i]->setChecked(i == 0);
        QObject::connect(buttons[i], &QRadioButton::toggled, &dialog,
                         [why, text = Reasons(plans[i])](bool on) {
                             if (on) {
                                 why->setText(text);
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
    why->setText(Reasons(plans[0]));
    why->setMinimumHeight(tallest);
    why->setAlignment(Qt::AlignTop | Qt::AlignLeft);
#ifdef _WIN32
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
    QObject::connect(use, &QPushButton::clicked, &dialog, &QDialog::accept);
    row->addWidget(myself);
    row->addStretch(1);
    row->addWidget(use);
    layout->addLayout(row);

    if (dialog.exec() == QDialog::Accepted) {
        const auto picked = std::ranges::find_if(
            buttons, [](const QRadioButton* button) { return button->isChecked(); });
        answer.plan = plans[picked == buttons.end()
                                ? 0
                                : static_cast<size_t>(picked - buttons.begin())];
#ifdef _WIN32
        answer.mouse_and_keyboard = mouse->isChecked();
#endif
    }
    LOG_INFO(Frontend, "Ember Auto Setup: {} on {}, {} MiB, {} cores, {} lines at {} Hz",
             answer.plan ? ProfileName(answer.plan->profile) : "settings kept",
             facts.gpu_name.empty() ? "an unknown card" : facts.gpu_name, facts.vram_bytes >> 20,
             facts.cores, facts.display_height, facts.refresh_hz);
    return answer;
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
