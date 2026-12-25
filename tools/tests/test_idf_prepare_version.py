# SPDX-FileCopyrightText: 2026 Daniel
# SPDX-License-Identifier: GPL-3.0-or-later

"""scripts/idf_prepare.py reads the version from platformio.ini and adds an optional label."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from idf_prepare import resolve_version

FLAGS = '-DCORE_DEBUG_LEVEL=1\n    -DAPP_VERSION=\\"1.2.1\\"\n'


class ResolveVersionTests(unittest.TestCase):
    def test_without_label_the_platformio_version_is_used_as_is(self):
        self.assertEqual("1.2.1", resolve_version(FLAGS, {}))

    def test_label_is_appended_after_a_dash(self):
        self.assertEqual("1.2.1-test", resolve_version(FLAGS, {"AURA_VERSION_LABEL": "test"}))

    def test_label_may_hold_dots_and_dashes(self):
        self.assertEqual("1.2.1-test-2.a", resolve_version(FLAGS, {"AURA_VERSION_LABEL": "test-2.a"}))

    def test_empty_or_unsafe_labels_are_rejected(self):
        for label in ("", "-test", "test-", "te st", 'te"st', "te\\st", "a..b"):
            with self.subTest(label=label), self.assertRaisesRegex(ValueError, "AURA_VERSION_LABEL"):
                resolve_version(FLAGS, {"AURA_VERSION_LABEL": label})

    def test_missing_platformio_version_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "APP_VERSION is missing"):
            resolve_version("-DCORE_DEBUG_LEVEL=1", {"AURA_VERSION_LABEL": "test"})

    def test_the_checked_in_platformio_version_parses(self):
        ini = (Path(__file__).resolve().parents[2] / "platformio.ini").read_text(encoding="utf-8")
        self.assertRegex(resolve_version(ini, {"AURA_VERSION_LABEL": "test"}), r"^\d+\.\d+\.\d+.*-test$")


if __name__ == "__main__":
    unittest.main()
