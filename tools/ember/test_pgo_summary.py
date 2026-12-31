# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later
import unittest

from pgo_summary import count

LOG = r"""
warning: D:\a\Lichii\Lichii\src\video_core\a.cpp: function control flow change detected (hash mismatch) ?F@@YAXXZ Hash = 1 up to 5 count discarded [-Wbackend-plugin]
warning: D:\a\Lichii\Lichii\src\video_core\b.cpp: function control flow change detected (hash mismatch) ?F@@YAXXZ Hash = 1 up to 0 count discarded [-Wbackend-plugin]
warning: D:\a\Lichii\Lichii\src\video_core\b.cpp: function control flow change detected (hash mismatch) ?G@?A0x12345678@@YAXXZ Hash = 1 up to 0 count discarded
warning: D:\a\Lichii\Lichii\src\video_core\one_follower.cpp: no profile data available for function ?H@@YAXXZ Hash = 2 [-Wbackend-plugin]
warning: D:/a/Lichii/Lichii/src/video_core/a.cpp: no profile data available for function ?I@@YAXXZ Hash = 2
warning: D:/a/Lichii/Lichii/src/video_core/b.cpp: no profile data available for function ?I@@YAXXZ Hash = 2
warning: D:\a\Lichii\Lichii\src\dynarmic\src\dynarmic\c.cpp: no profile data available for function ?A0x1 Hash = 2
""".splitlines()


class PgoSummary(unittest.TestCase):
    def test_counts(self):
        self.assertEqual(count(LOG, {"src/video_core/one_follower.cpp"}),
                         {"mismatch": 2, "with_counts": 1, "shared": 2, "own": 1})


if __name__ == "__main__":
    unittest.main()
