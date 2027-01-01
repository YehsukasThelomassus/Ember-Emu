// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/ember_settings.h"

#include <algorithm>
#include <array>
#include <map>
#include <memory>

#include <QCoreApplication>

#include "common/settings.h"
#include "qt_common/config/shared_translation.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/fritchii/max_resolution.h"

namespace EmberSettings {
namespace {

const Settings::BasicSetting* Find(const std::string& label) {
    for (const auto* keys :
         {&Settings::values.linkage.by_key, &UISettings::values.linkage.by_key}) {
        if (const auto it = keys->find(label); it != keys->end()) {
            return it->second;
        }
    }
    return nullptr;
}

/// Settings whose row in the settings window has no text in the translation table, or one that
/// could mean two settings.
QString OwnName(const std::string& label) {
    static const std::map<std::string, const char*> names{
        {"oot_anti_aliasing", QT_TRANSLATE_NOOP("EmberSettings", "Upscaler")},
        {"oot_render_height", QT_TRANSLATE_NOOP("EmberSettings", "Resolution")},
        {"oot_upscale_output", QT_TRANSLATE_NOOP("EmberSettings", "Upscale to")},
        {"resolution_setup", QT_TRANSLATE_NOOP("EmberSettings", "Resolution scale")},
        {"oot_30fps", QT_TRANSLATE_NOOP("EmberSettings", "30 FPS mode")},
        {"oot_high_refresh", QT_TRANSLATE_NOOP("EmberSettings", "High refresh rate")},
        {"oot_high_refresh_cap", QT_TRANSLATE_NOOP("EmberSettings", "High refresh rate limit")},
        {"use_speed_limit", QT_TRANSLATE_NOOP("EmberSettings", "Limit the game's speed")},
        {"current_speed_mode", QT_TRANSLATE_NOOP("EmberSettings", "Game speed")},
        {"vulkan_device", QT_TRANSLATE_NOOP("EmberSettings", "Graphics card in the list")},
        {"vulkan_device_name", QT_TRANSLATE_NOOP("EmberSettings", "Graphics card")},
        {"bg_red", QT_TRANSLATE_NOOP("EmberSettings", "Background colour, red")},
        {"bg_green", QT_TRANSLATE_NOOP("EmberSettings", "Background colour, green")},
        {"bg_blue", QT_TRANSLATE_NOOP("EmberSettings", "Background colour, blue")},
        {"post_shader_chain", QT_TRANSLATE_NOOP("EmberSettings", "Picture effects")},
        {"post_shader_preset", QT_TRANSLATE_NOOP("EmberSettings", "Picture effects preset")},
        {"ember_tuning", QT_TRANSLATE_NOOP("EmberSettings", "Ember Adaptive Tuning")},
        {"ember_report", QT_TRANSLATE_NOOP("EmberSettings", "Performance Report")},
        {"ember_history", QT_TRANSLATE_NOOP("EmberSettings", "Settings History")},
        {"show_perf_overlay", QT_TRANSLATE_NOOP("EmberSettings", "Performance Overlay")},
        {"perf_overlay_times", QT_TRANSLATE_NOOP("EmberSettings", "Overlay: Frame Times")},
        {"perf_overlay_low", QT_TRANSLATE_NOOP("EmberSettings", "Overlay: 1% low")},
    };
    const auto it = names.find(label);
    return it == names.end() ? QString{}
                             : QCoreApplication::translate("EmberSettings", it->second);
}

QString Translated(const Settings::BasicSetting& setting) {
    static const auto table = ConfigurationShared::InitializeTranslations(qApp);
    const auto it = table->find(setting.Id());
    QString name = it == table->end() ? QString{} : it->second.first.trimmed();
    while (name.endsWith(QLatin1Char(':'))) {
        name.chop(1);
    }
    return name;
}

QString Height(const std::string& value, const QString& zero) {
    return value == "0" ? zero : QString::fromStdString(value) + QLatin1Char('p');
}

} // Anonymous namespace

QString NameOf(const std::string& label) {
    QString name = OwnName(label);
    if (const auto* const setting = Find(label); name.isEmpty() && setting != nullptr) {
        name = Translated(*setting);
    }
    if (name.isEmpty()) {
        name = QString::fromStdString(label);
        name.replace(QLatin1Char('_'), QLatin1Char(' '));
        name = name.left(1).toUpper() + name.mid(1);
    }
    return name;
}

QString ValueOf(const std::string& label, const std::string& value) {
    const auto tr = [](const char* text) {
        return QCoreApplication::translate("EmberSettings", text);
    };
    if (label == "oot_render_height") {
        return Height(value, tr("automatic"));
    }
    if (label == "oot_upscale_output") {
        return Height(value, tr("automatic"));
    }
    if (label == "ember_tuning") {
        return value.empty() ? tr("suggest changes") : value == "auto" ? tr("by itself") : tr("off");
    }
    if (label == "vulkan_device_name") {
        return QString::fromStdString(value);
    }
    const auto* const setting = Find(label);
    if (setting == nullptr) {
        return {};
    }
    const QString text = QString::fromStdString(value);
    if (setting->IsEnum()) {
        static const auto lists = ConfigurationShared::ComboboxEnumeration(qApp);
        bool number = false;
        const u32 index = text.toUInt(&number);
        if (const auto it = lists->find(setting->EnumIndex()); number && it != lists->end()) {
            for (const auto& [entry, shown] : it->second) {
                if (entry == index) {
                    return shown;
                }
            }
        }
        if (number && label == "use_vsync") {
            // The settings window fills this list from what the driver offers.
            static constexpr std::array<const char*, 4> modes{
                QT_TRANSLATE_NOOP("EmberSettings", "off"),
                QT_TRANSLATE_NOOP("EmberSettings", "Mailbox"),
                QT_TRANSLATE_NOOP("EmberSettings", "on"),
                QT_TRANSLATE_NOOP("EmberSettings", "on, relaxed"),
            };
            return index < modes.size() ? tr(modes[index]) : text;
        }
        return text;
    }
    if (value == "true" || value == "false") {
        return value == "true" ? tr("on") : tr("off");
    }
    bool number = false;
    static_cast<void>(text.toDouble(&number));
    return number ? text : QString{};
}

std::vector<std::pair<std::string, std::string>> Picture() {
    std::vector<std::pair<std::string, std::string>> out;
    const auto& values = Settings::values;
    const auto add = [&out](const Settings::BasicSetting& setting) {
        const std::string& label = setting.GetLabel();
        out.emplace_back(NameOf(label).toStdString(),
                         ValueOf(label, setting.ToString()).toStdString());
    };
    add(values.use_docked_mode);
    out.emplace_back(QCoreApplication::translate("EmberSettings", "Max Resolution").toStdString(),
                     ValueOf("oot_30fps", FritchiiMaxResolution::Saved() ? "true" : "false")
                         .toStdString());
    add(values.oot_render_height);
    add(values.oot_anti_aliasing);
    add(values.oot_upscale_output);
    if (values.nvidia_dlss.GetValue()) {
        add(values.nvidia_dlss);
        add(values.nvidia_dlss_quality);
    }
    if (values.resolution_setup.GetValue() != Settings::ResolutionSetup::Res1X) {
        add(values.resolution_setup);
    }
    add(values.oot_30fps);
    add(values.oot_high_refresh);
    if (values.oot_high_refresh.GetValue()) {
        add(values.oot_high_refresh_cap);
    }
    add(values.occlusion_speedup);
    add(values.max_anisotropy);
    add(values.oot_texture_sharpness);
    add(values.vsync_mode);
    return out;
}

} // namespace EmberSettings
