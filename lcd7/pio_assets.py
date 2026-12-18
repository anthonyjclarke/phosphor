# PlatformIO script: packs assets/ as build.sh does, with lcd7/assets/ added, and adds the pack to what a USB upload writes.
import os
import shutil
import subprocess

Import("env")  # noqa: F821 (given by PlatformIO)

root = env.subst("$PROJECT_DIR")  # noqa: F821
out = os.path.join(env.subst("$BUILD_DIR"), "assets.bin")  # noqa: F821


def version():
    r = subprocess.run(["git", "describe", "--tags", "--always"], cwd=root, capture_output=True, text=True)
    return (r.stdout.strip() or "dev") + "-lcd7"


env.Append(CPPDEFINES=[("FW_VERSION", env.StringifyMacro(version()))])  # noqa: F821
both = os.path.join(env.subst("$BUILD_DIR"), "assets")  # noqa: F821
shutil.rmtree(both, ignore_errors=True)
shutil.copytree(os.path.join(root, "assets"), both)
shutil.copytree(os.path.join(root, "lcd7", "assets"), os.path.join(both, "lcd7"))
subprocess.run(["python3", os.path.join(root, "tools", "pack_assets.py"), both, out, version()], check=True)
env.Append(FLASH_EXTRA_IMAGES=[("0x910000", out)])  # the "assets" partition in firmware/partitions.csv  # noqa: F821
