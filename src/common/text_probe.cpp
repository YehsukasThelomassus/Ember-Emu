// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>

#include <fmt/format.h>

#include "common/logging.h"
#include "common/text_probe.h"

namespace Common::TextProbe {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

struct Picture {
    u32 width, height, format;
    u32 number; ///< in the order they were first seen, in place of the address
    Clock::time_point last;
    bool shown;
};

constexpr u32 MaxLines = 6000;
std::mutex g_mutex;
std::map<u64, Picture> g_pictures; ///< by address and size
std::map<u64, u32> g_numbers;      ///< address -> number
u32 g_lines{}, g_held{}, g_frames{};
Clock::time_point g_moved{};
int g_playing{-1};

void Line(const std::string& text) {
    if (g_lines < MaxLines) {
        ++g_lines;
        LOG_INFO(Input, "Text probe: {}", text);
    }
}

} // Anonymous namespace

bool On() {
    static const bool on = [] {
        const char* const value = std::getenv("FRITCHII_EMBER_TEXT_PROBE");
        return value != nullptr && value[0] == '1';
    }();
    return on;
}

void Sampled(u64 address, u32 width, u32 height, u32 format) {
    // A line of text or a box of them: wider than high, and not a whole picture.
    if (width < 160 || width > 1920 || height < 16 || height > 420 || width < height) {
        return;
    }
    std::scoped_lock lock{g_mutex};
    const u64 key = address ^ (u64{width} << 52) ^ (u64{height} << 40);
    const auto now = Clock::now();
    if (const auto it = g_pictures.find(key); it != g_pictures.end()) {
        it->second.last = now;
        return;
    }
    if (g_pictures.size() >= 4096) {
        return;
    }
    const u32 number = g_numbers.try_emplace(address, static_cast<u32>(g_numbers.size())).first->second;
    g_pictures.emplace(key, Picture{width, height, format, number, now, false});
}

void Buttons(u32 held) {
    std::scoped_lock lock{g_mutex};
    const u32 pressed = held & ~g_held;
    g_held = held;
    for (u32 i = 0; i < 4; ++i) {
        if (pressed & (1U << i)) {
            Line(fmt::format("press {} ({})", "ABXY"[i],
                             g_playing == 1 ? "camera runs" : g_playing == 0 ? "camera stopped" : "?"));
        }
    }
}

void Step(bool found, u32 camera_frames) {
    std::scoped_lock lock{g_mutex};
    const auto now = Clock::now();
    if (camera_frames != g_frames) {
        g_frames = camera_frames;
        g_moved = now;
    }
    const int playing = !found ? -1 : now - g_moved < 200ms ? 1 : 0;
    if (playing != g_playing) {
        g_playing = playing;
        Line(playing == 1 ? "camera runs" : playing == 0 ? "camera stopped" : "no camera patch");
    }
    for (auto& [key, picture] : g_pictures) {
        const bool shown = now - picture.last < 150ms;
        if (shown != picture.shown) {
            picture.shown = shown;
            Line(fmt::format("{} #{} {}x{} format {}", shown ? "+" : "-", picture.number, picture.width,
                             picture.height, picture.format));
        }
    }
}

} // namespace Common::TextProbe
