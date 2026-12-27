#!/usr/bin/env python3
"""platform/ios/check_app.py's rules, without a Mac: made-up programs against
the real PrivacyInfo.xcprivacy. The real program is checked by build_ios.sh."""
import copy
import plistlib
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "platform/ios"))
import check_app  # noqa: E402

MANIFEST = plistlib.loads((ROOT / "platform/ios" / check_app.MANIFEST).read_bytes())
ENGINE = {"_stat", "_fstat", "_lstat", "_mach_absolute_time", "_malloc"}


def problems(imports=ENGINE, selectors=frozenset({"systemUptime"}), libraries=(), info=None, manifest=MANIFEST):
    return check_app.problems(imports, selectors, libraries, info or {}, manifest)


class CheckApp(unittest.TestCase):
    def test_manifest_is_whole(self):
        self.assertIs(MANIFEST["NSPrivacyTracking"], False)
        self.assertEqual(MANIFEST["NSPrivacyTrackingDomains"], [])
        self.assertEqual(MANIFEST["NSPrivacyCollectedDataTypes"], [])

    def test_engine_passes(self):
        self.assertEqual(problems(), [])

    def test_missing_manifest(self):
        self.assertIn("no PrivacyInfo.xcprivacy", problems(manifest=None)[0])

    def test_each_declared_reason_is_needed(self):
        for index in range(len(MANIFEST["NSPrivacyAccessedAPITypes"])):
            less = copy.deepcopy(MANIFEST)
            gone = less["NSPrivacyAccessedAPITypes"].pop(index)["NSPrivacyAccessedAPIType"]
            found = problems(manifest=less)
            self.assertEqual(len(found), 1)
            self.assertIn(gone, found[0])

    def test_empty_reasons_do_not_count(self):
        empty = copy.deepcopy(MANIFEST)
        empty["NSPrivacyAccessedAPITypes"][0]["NSPrivacyAccessedAPITypeReasons"] = []
        self.assertEqual(len(problems(manifest=empty)), 1)

    def test_undeclared_calls(self):
        for name, category in (("_statfs", "DiskSpace"), ("_fstatvfs", "DiskSpace"),
                               ("_NSURLVolumeAvailableCapacityKey", "DiskSpace"),
                               ("_OBJC_CLASS_$_NSUserDefaults", "UserDefaults")):
            found = problems(imports=ENGINE | {name})
            self.assertEqual(len(found), 1, name)
            self.assertIn(category, found[0])
        self.assertIn("ActiveKeyboards", problems(selectors={"activeInputModes"})[0])

    def test_bluetooth_needs_its_text(self):
        imports = ENGINE | {"_OBJC_CLASS_$_CBCentralManager"}
        self.assertIn("NSBluetoothAlwaysUsageDescription", problems(imports=imports)[0])
        self.assertEqual(problems(imports=imports, info={"NSBluetoothAlwaysUsageDescription": "why"}), [])

    def test_test_store_stays_out(self):
        self.assertEqual(len(problems(libraries=["@rpath/StoreKitTest.framework/StoreKitTest"])), 1)


if __name__ == "__main__":
    unittest.main()
