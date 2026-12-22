"""Injects CS_VERSION (from the VERSION file) and CS_PIO_ENV into the build.

Same job as camillia-mt's tools/set_app_version.py: scripts/release.sh writes
VERSION before it builds, so the version the OLED shows is the version the
release was tagged with. The leading "v" is dropped because the display
prints "v" CS_VERSION itself.
"""

Import("env")  # noqa: F821  - injected by PlatformIO/SCons

import os

version_path = os.path.join(env.subst("$PROJECT_DIR"), "VERSION")  # noqa: F821
try:
    with open(version_path, "r", encoding="utf-8") as fh:
        version = fh.read().strip()
except OSError:
    version = ""

# scripts/ota-push.sh labels local builds, e.g. "1.0.1+dev.5f5e9b9".
version = os.environ.get("CS_VERSION_OVERRIDE", "").strip() or version

if version.startswith("v"):
    version = version[1:]
# The OTA updater fetches the release asset named after this env.
env.Append(CPPDEFINES=[("CS_PIO_ENV", env.StringifyMacro(env["PIOENV"]))])  # noqa: F821

if version:
    env.Append(CPPDEFINES=[("CS_VERSION", env.StringifyMacro(version))])  # noqa: F821
    print("[set_app_version] CS_VERSION=%s" % version)
else:
    # Not fatal: status_display.h falls back to a placeholder.
    print("[set_app_version] VERSION file not readable; CS_VERSION left at its default")
