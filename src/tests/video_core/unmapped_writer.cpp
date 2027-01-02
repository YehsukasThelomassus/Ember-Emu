// SPDX-FileCopyrightText: Copyright 2027 Ember contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "video_core/unmapped_writer.h"

using VideoCommon::g_gpu_map_changes;
using VideoCommon::UnmappedWriter;

TEST_CASE("A writer without a mapped target counts only after a mapping changed",
          "[video_core][split_writes]") {
    UnmappedWriter writer;
    CHECK(writer.Newest(0) == 0);
    CHECK(writer.Newest(7) == 7);

    CHECK(writer.Note(10, g_gpu_map_changes) == 0);
    CHECK(writer.Newest(0) == 0);
    CHECK(writer.Newest(7) == 7);
    CHECK(writer.Newest(12) == 12);
    ++g_gpu_map_changes;
    CHECK(writer.Newest(0) == 10);
    CHECK(writer.Newest(7) == 10);
    CHECK(writer.Newest(12) == 12);

    // The next one takes its place. The older one may write after all, so its position comes back.
    CHECK(writer.Note(20, g_gpu_map_changes) == 10);
    CHECK(writer.Newest(10) == 10);
    CHECK(writer.Note(30, g_gpu_map_changes) == 0);
    CHECK(writer.Newest(10) == 10);

    // A change between the look at the page tables and the note is not missed.
    const u64 before = g_gpu_map_changes;
    ++g_gpu_map_changes;
    CHECK(writer.Note(40, before) == 0); // 40 stands for 30 too
    CHECK(writer.Newest(30) == 40);

    writer.Reset();
    CHECK(writer.Newest(0) == 0);
}
