# PlatformIO script: packs assets/ as build.sh does and adds the pack to what a USB upload writes.
import os
import subprocess

Import("env")  # noqa: F821 (given by PlatformIO)

root = env.subst("$PROJECT_DIR")  # noqa: F821
out = os.path.join(env.subst("$BUILD_DIR"), "assets.bin")  # noqa: F821


def version():
    r = subprocess.run(["git", "describe", "--tags", "--always"], cwd=root, capture_output=True, text=True)
    return (r.stdout.strip() or "dev") + "-lcd7"


env.Append(CPPDEFINES=[("FW_VERSION", env.StringifyMacro(version()))])  # noqa: F821
os.makedirs(os.path.dirname(out), exist_ok=True)
subprocess.run(["python3", os.path.join(root, "tools", "pack_assets.py"), os.path.join(root, "assets"), out, version()], check=True)
env.Append(FLASH_EXTRA_IMAGES=[("0x910000", out)])  # the "assets" partition in firmware/partitions.csv  # noqa: F821
