"""Build the clang and lld that compile a disc on an Android phone.

    python tools/android_clang.py OUT --ndk DIR              builds in build/android/llvm
    python tools/android_clang.py OUT --ndk DIR --work DIR   builds in a folder of your choice

Runs on Windows, Linux and macOS. OUT gets libllvm.so, which is a program: Android only starts
files with such a name. It is clang and lld in one, for AArch64 alone, and its first argument
says which. Beside it are clang's own headers and LLVM's license. That is about 3,000 files to
compile; a second call only does what is new.
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

from build import visual_studio_environment

ROOT = Path(__file__).resolve().parent.parent

VERSION = "23.1.8"
SOURCE = f"https://github.com/llvm/llvm-project/releases/download/llvmorg-{VERSION}/llvm-project-{VERSION}.src.tar.xz"
CHECKSUM = "3c29e3e3f31b01df916fabbbf3590bb1901e6e88f96daa1891f9722a33916433"
# The oldest Android with memfd_create, which the guest's memory needs.
PLATFORM = 30

SETTINGS = {
    "CMAKE_BUILD_TYPE": "Release",
    "ANDROID_ABI": "arm64-v8a",
    "ANDROID_PLATFORM": f"android-{PLATFORM}",
    "ANDROID_STL": "c++_static",
    "LLVM_ENABLE_PROJECTS": "clang;lld",
    "LLVM_TARGETS_TO_BUILD": "AArch64",
    "LLVM_HOST_TRIPLE": f"aarch64-linux-android{PLATFORM}",
    "LLVM_DEFAULT_TARGET_TRIPLE": f"aarch64-linux-android{PLATFORM}",
    "LLVM_TOOL_LLVM_DRIVER_BUILD": "ON",
    "LLVM_PARALLEL_LINK_JOBS": "2",
    "CLANG_DEFAULT_LINKER": "lld",
}
OFF = ("LLVM_ENABLE_ZLIB", "LLVM_ENABLE_ZSTD", "LLVM_ENABLE_LIBXML2", "LLVM_ENABLE_LIBEDIT", "LLVM_ENABLE_CURL",
       "LLVM_ENABLE_HTTPLIB", "LLVM_ENABLE_LIBPFM", "LLVM_ENABLE_PLUGINS", "LLVM_ENABLE_ASSERTIONS",
       "LLVM_ENABLE_BINDINGS", "LLVM_INCLUDE_TESTS", "LLVM_INCLUDE_EXAMPLES", "LLVM_INCLUDE_BENCHMARKS",
       "LLVM_INCLUDE_DOCS", "CLANG_ENABLE_STATIC_ANALYZER", "CLANG_ENABLE_OBJC_REWRITER", "CLANG_PLUGIN_SUPPORT",
       "CLANG_INCLUDE_TESTS", "CLANG_INCLUDE_DOCS", "CLANG_SPAWN_CC1",
       # It would name the commit of this repository, and every library would be compiled again after the next one.
       "LLVM_APPEND_VC_REV")
# Everything else that would go into the one program too.
OTHER_TOOLS = ("DSYMUTIL", "LLVM_AR", "LLVM_CGDATA", "LLVM_CXXFILT", "LLVM_DEBUGINFOD_FIND", "LLVM_DWP",
               "LLVM_GSYMUTIL", "LLVM_IFS", "LLVM_LIBTOOL_DARWIN", "LLVM_LIPO", "LLVM_ML", "LLVM_MT", "LLVM_NM",
               "LLVM_OBJCOPY", "LLVM_OBJDUMP", "LLVM_OFFLOAD_BINARY", "LLVM_PROFDATA", "LLVM_RC", "LLVM_READOBJ",
               "LLVM_READTAPI", "LLVM_SIZE", "LLVM_SYMBOLIZER", "LLVM_COV", "SANCOV")
# The tests are most of the files, and nothing here builds them.
PARTS, LEFT_OUT = {"cmake", "llvm", "clang", "lld", "libc", "libunwind", "third-party"}, {"test", "unittests"}
# All that the code of a game library asks for (runtime/library/library.h).
HEADERS = ("std*.h", "__std*.h", "limits.h", "float.h", "__float*.h")


def wanted(member, folder):
    parts = member.name.split("/")
    if len(parts) > 2 and (parts[1] not in PARTS or (len(parts) > 3 and parts[2] in LEFT_OUT)):
        return None
    return tarfile.tar_filter(member, folder)


def source_folder(work):
    folder = work / f"llvm-project-{VERSION}.src"
    if folder.is_dir():
        return folder
    archive = work / SOURCE.rsplit("/", 1)[1]
    if not archive.exists():
        draft = archive.with_name(archive.name + ".part")
        with urllib.request.urlopen(SOURCE) as source, open(draft, "wb") as target:
            shutil.copyfileobj(source, target)
        draft.rename(archive)
    with open(archive, "rb") as file:
        if hashlib.file_digest(file, "sha256").hexdigest() != CHECKSUM:
            raise SystemExit(f"{archive} is not the file that was expected. Delete it and try again.")
    draft = work / "unpacking"
    shutil.rmtree(draft, ignore_errors=True)
    with tarfile.open(archive) as packed:
        packed.extractall(draft, filter=wanted)
    next(draft.iterdir()).rename(folder)
    draft.rmdir()
    return folder


def build(out, ndk, work, jobs):
    work.mkdir(parents=True, exist_ok=True)
    source, folder = source_folder(work), work / "build"
    settings = {**SETTINGS, **dict.fromkeys(OFF, "OFF"), **{f"LLVM_TOOL_{name}_BUILD": "OFF" for name in OTHER_TOOLS},
                "CMAKE_TOOLCHAIN_FILE": ndk / "build" / "cmake" / "android.toolchain.cmake"}
    if shutil.which("ccache"):
        settings["LLVM_CCACHE_BUILD"] = "ON"
    # LLVM first makes tools for this computer, with its own compiler.
    env = dict(os.environ)
    if sys.platform == "win32" and not shutil.which("cl"):
        env = visual_studio_environment()
    if sys.platform == "win32":
        # A GCC on the path would come first, and its programs may meet another one's libraries.
        env["CC"] = env["CXX"] = "cl"
    cmake = shutil.which("cmake", path=env.get("PATH") or env.get("Path"))
    subprocess.run([cmake, "-G", "Ninja", "-S", source / "llvm", "-B", folder,
                    *(f"-D{name}={value.as_posix() if isinstance(value, Path) else value}" for name, value in settings.items())],
                   env=env, check=True)
    subprocess.run([cmake, "--build", folder, "-j", str(jobs), "--target", "llvm-driver"], env=env, check=True)

    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    strip = next((ndk / "toolchains" / "llvm" / "prebuilt").glob("*/bin/llvm-strip*"))
    subprocess.run([strip, "--strip-all", "-o", out / "libllvm.so", folder / "bin" / "llvm"], check=True)
    (out / "include").mkdir()
    for pattern in HEADERS:
        for path in (source / "clang" / "lib" / "Headers").glob(pattern):
            shutil.copy2(path, out / "include" / path.name)
    shutil.copy2(source / "llvm" / "LICENSE.TXT", out / "LICENSE.txt")
    (out / "version.txt").write_text(f"clang {VERSION} for Android {PLATFORM}\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=Path)
    parser.add_argument("--ndk", type=Path, default=os.environ.get("ANDROID_NDK_HOME"), help="or ANDROID_NDK_HOME")
    parser.add_argument("--work", type=Path, default=ROOT / "build" / "android" / "llvm")
    parser.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 4) * 3 // 4))
    args = parser.parse_args()
    if not args.ndk or not (args.ndk / "source.properties").is_file():
        raise SystemExit("Name the folder of the NDK with --ndk.")
    build(args.out.resolve(), args.ndk.resolve(), args.work.resolve(), args.jobs)
    size = (args.out / "libllvm.so").stat().st_size
    print(f"{args.out}: clang and lld {VERSION}, {size / 1e6:.0f} MB")


if __name__ == "__main__":
    main()
