// SPDX-FileCopyrightText: Copyright 2026 Ember
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdlib>
#include <iostream>

// The preview logs nothing; an error (an unknown colour name) ends it.
#define LOG_ERROR(channel, text, value) (std::cerr << text << ' ' << value << '\n', std::exit(1))
