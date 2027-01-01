// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <type_traits>

#include "common/common_types.h"

// Lines of fields with a | between them, for Ember's small files (ember-tuning.ini,
// ember-sessions.ini). No locale: a comma as the decimal mark must not end up in them.
namespace Ember::Text {

inline std::string Clean(std::string_view text) {
    std::string out{text};
    std::erase_if(out, [](char c) { return c == '|' || c == '\n' || c == '\r'; });
    return out;
}

inline void Put(std::string& out, std::string_view text) {
    out += '|';
    out += Clean(text);
}
inline void Put(std::string& out, double value) {
    char buffer[64];
    const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 4);
    Put(out, end.ec == std::errc{} ? std::string_view{buffer, end.ptr} : std::string_view{"0"});
}
template <typename T>
    requires std::is_integral_v<T>
void Put(std::string& out, T value) {
    Put(out, std::string_view{std::to_string(static_cast<s64>(value))});
}

/// The fields of one line, read in the order they were put.
class Fields {
public:
    explicit Fields(std::string_view line) : rest{line} {}

    std::string_view Text() {
        if (done) {
            ok = false;
            return {};
        }
        const size_t end = rest.find('|');
        const std::string_view field = rest.substr(0, end);
        done = end == std::string_view::npos;
        rest = done ? std::string_view{} : rest.substr(end + 1);
        return field;
    }
    template <typename T>
    T Number() {
        const std::string_view text = Text();
        T value{};
        const auto end = std::from_chars(text.data(), text.data() + text.size(), value);
        ok = ok && end.ec == std::errc{} && end.ptr == text.data() + text.size();
        if constexpr (std::is_floating_point_v<T>) {
            ok = ok && std::isfinite(value);
        }
        return value;
    }
    template <typename E>
    E Enum(u32 count) {
        const u32 value = Number<u32>();
        ok = ok && value < count;
        return ok ? static_cast<E>(value) : E{};
    }
    bool Flag() {
        return Number<u32>() != 0;
    }
    /// Nothing missing or unreadable so far.
    [[nodiscard]] bool Good() const {
        return ok;
    }
    /// Every field was there and valid, and none is left.
    [[nodiscard]] bool Whole() const {
        return ok && done;
    }

private:
    std::string_view rest;
    bool ok = true;
    bool done = false;
};

} // namespace Ember::Text
