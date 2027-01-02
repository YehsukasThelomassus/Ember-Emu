// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "common/memory_detect.h"

// A manifest that is merged wrongly changes nothing that anybody would notice, except the speed.
TEST_CASE("The manifest's heap is the one Windows uses", "[common]") {
    REQUIRE(Common::HasSegmentHeap());
}
