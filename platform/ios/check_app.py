#!/usr/bin/env python3
"""Check a built iOS app for what App Store Connect refuses at upload.

    python3 -B platform/ios/check_app.py <App>.app

build_ios.sh runs it after every build. It reads the built program, so it also
sees what a vendored library or a game's own engine change brought in:

- calls Apple wants a reason for, against PrivacyInfo.xcprivacy at the root of
  the app (Apple: "Describing use of required reason API", ITMS-91053);
- classes that open the player's private things, against the texts in
  Info.plist that explain them (ITMS-90683), used or not;
- Xcode's test store (CLOVE_IOS_STORE_TEST), which must not reach a player.

A pass is no promise from Apple: only an upload is. The names are Apple's
lists as of December 2026; the selectors creationDate and modificationDate are
left out, because other classes have them too.
"""
import plistlib
import re
import subprocess
import sys
from pathlib import Path

MANIFEST = "PrivacyInfo.xcprivacy"
CATEGORY = "NSPrivacyAccessedAPICategory"

# What the program imports (nm -u) or the selectors it sends (strings).
REASONS = {
    "FileTimestamp": (
        r"_(f|l)?stat|_fstatat|_f?getattrlist(at|bulk)?|_NSFile(Creation|Modification)Date"
        r"|_NSURL(Creation|ContentModification)DateKey",
        r"fileModificationDate"),
    "SystemBootTime": (r"_mach_absolute_time", r"systemUptime"),
    "DiskSpace": (
        r"_f?statv?fs|_NSFileSystem(Free)?Size"
        r"|_NSURLVolume(Available|Total)Capacity\w*Key", r"(?!)"),
    "ActiveKeyboards": (r"(?!)", r"activeInputModes"),
    "UserDefaults": (r"_OBJC_CLASS_\$_NSUserDefaults", r"(?!)"),
}

PURPOSES = {
    r"_OBJC_CLASS_\$_CB(Central|Peripheral)Manager": "NSBluetoothAlwaysUsageDescription",
    r"_OBJC_CLASS_\$_AVCaptureDevice": "NSCameraUsageDescription",
    r"_OBJC_CLASS_\$_AVAudioRecorder": "NSMicrophoneUsageDescription",
    r"_OBJC_CLASS_\$_CLLocationManager": "NSLocationWhenInUseUsageDescription",
    r"_OBJC_CLASS_\$_PHPhotoLibrary": "NSPhotoLibraryUsageDescription",
    r"_OBJC_CLASS_\$_ATTrackingManager": "NSUserTrackingUsageDescription",
}


def matches(pattern, names):
    return sorted(name for name in names if re.fullmatch(pattern, name))


def problems(imports, selectors, libraries, info, manifest):
    """What is wrong, one line each. manifest is None when the app has none."""
    found = []
    declared = {}
    if manifest is None:
        found.append(f"no {MANIFEST} at the root of the app")
    else:
        for entry in manifest.get("NSPrivacyAccessedAPITypes", []):
            declared[entry.get("NSPrivacyAccessedAPIType")] = entry.get("NSPrivacyAccessedAPITypeReasons")
        for name, (symbol, selector) in REASONS.items():
            used = matches(symbol, imports) + matches(selector, selectors)
            if used and not declared.get(CATEGORY + name):
                found.append(f"{MANIFEST} gives no reason for {CATEGORY}{name}: {', '.join(used)}")
    for symbol, key in PURPOSES.items():
        used = matches(symbol, imports)
        if used and not info.get(key):
            found.append(f"Info.plist has no {key}: {', '.join(used)}")
    if any("StoreKitTest" in library for library in libraries):
        found.append("Xcode's test store is built in (CLOVE_IOS_STORE_TEST)")
    return found


def output(*command):
    return subprocess.run(command, check=True, stdout=subprocess.PIPE).stdout.decode("utf-8", "replace")


def check(app):
    info = plistlib.loads((app / "Info.plist").read_bytes())
    program = str(app / info["CFBundleExecutable"])
    path = app / MANIFEST
    manifest = plistlib.loads(path.read_bytes()) if path.is_file() else None
    imports = {line.split()[-1] for line in output("xcrun", "nm", "-u", program).splitlines() if line.strip()}
    selectors = set(output("xcrun", "strings", "-", program).splitlines())
    libraries = output("xcrun", "otool", "-L", program).splitlines()[1:]
    if not imports:
        return [f"nm lists nothing that {program} imports, so nothing could be checked"]
    return problems(imports, selectors, libraries, info, manifest)


def main():
    if len(sys.argv) != 2 or not Path(sys.argv[1]).is_dir():
        sys.exit("usage: check_app.py <App>.app")
    app = Path(sys.argv[1])
    found = check(app)
    for line in found:
        print(f"check_app.py: {line}", file=sys.stderr)
    if found:
        sys.exit(1)
    print(f"   {app.name}: privacy manifest and Info.plist cover what the program uses")


if __name__ == "__main__":
    main()
