"""Build the app for Android, an APK for phones and tablets with a 64-bit ARM processor.

    python tools/android.py                        build/android/the-found-expedition.apk
    python tools/android.py --install              and puts it on the device adb knows
    python tools/android.py --clang DIR            with the compiler tools/android_clang.py made in DIR
    python tools/android.py --version nightly-20261224-abc1234 --code 57 --release

Needs the Android SDK (ANDROID_HOME, or where Android Studio puts it) with the platform, the build tools and the
NDK named below, and a JDK. There is no Gradle: the program is built by CMake, the few Java files by javac, and the
SDK's own tools make the APK. Without --release it can be debugged, and adb can look into its folders.

The key is build/android/debug.jks, made here, unless FE_KEYSTORE names another one. Its password is in
FE_KEYSTORE_PASSWORD, or in a file beside it that ends in .pass and is only handed on. Android installs an update
only with the key of the version before.
"""

import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

import package
import translator

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "android"
SOURCE = ROOT / "android"
ABI = "arm64-v8a"
NDK, PLATFORM, TOOLS, CMAKE = "30.0.16248370", "android-37.2", "37.0.0", "4.4.5"
OLDEST = int(re.search(r'minSdkVersion="(\d+)"', (SOURCE / "AndroidManifest.xml").read_text(encoding="utf-8"))[1])
END = ".exe" if sys.platform == "win32" else ""
SCRIPT = ".bat" if sys.platform == "win32" else ""


def run(*command, **kwargs):
    done = subprocess.run([str(part) for part in command], **kwargs)
    if done.returncode:
        raise SystemExit(f"{Path(str(command[0])).name} failed ({done.returncode}).")


def sdk():
    places = [os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"),
              Path(os.environ.get("LOCALAPPDATA", "")) / "Android" / "Sdk", Path.home() / "Android" / "Sdk",
              Path.home() / "Library" / "Android" / "sdk"]
    found = next((Path(place) for place in places if place and (Path(place) / "platforms").is_dir()), None)
    if not found:
        raise SystemExit("No Android SDK found. Name it in ANDROID_HOME.")
    for part in (f"ndk/{NDK}", f"platforms/{PLATFORM}", f"build-tools/{TOOLS}"):
        if not (found / part).is_dir():
            raise SystemExit(f'{found} has no {part}. Install it: sdkmanager "{part.replace("/", ";")}"')
    return found


def java(name):
    home = os.environ.get("JAVA_HOME")
    path = Path(home) / "bin" / (name + END) if home else None
    found = path if path and path.is_file() else shutil.which(name)
    if not found:
        raise SystemExit(f"No {name} found. Install a JDK and name it in JAVA_HOME.")
    return found


def build_program(home, jobs):
    """libmain.so and librecomp.so."""
    own = home / "cmake" / CMAKE / "bin"
    cmake = own / f"cmake{END}" if own.is_dir() else shutil.which("cmake")
    folder = OUT / "program"
    settings = {"CMAKE_TOOLCHAIN_FILE": (home / "ndk" / NDK / "build" / "cmake" / "android.toolchain.cmake").as_posix(),
                "ANDROID_ABI": ABI, "ANDROID_PLATFORM": f"android-{OLDEST}", "ANDROID_STL": "c++_static",
                "CMAKE_BUILD_TYPE": "Release", "Python3_EXECUTABLE": Path(sys.executable).as_posix()}
    if (own / f"ninja{END}").is_file():
        settings["CMAKE_MAKE_PROGRAM"] = (own / f"ninja{END}").as_posix()
    run(cmake, "-G", "Ninja", "-S", ROOT, "-B", folder, *(f"-D{name}={value}" for name, value in settings.items()))
    run(cmake, "--build", folder, "-j", jobs, "--target", "the-found-expedition", "recomp")
    return folder


def files_below(folder):
    return sorted(path for path in folder.rglob("*") if path.is_file())


def write_licenses(folder, program, clang):
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    folder.mkdir(parents=True)
    (folder / "licenses.txt").write_text(package.filled("android/licenses.txt", SOURCE=f"{package.SOURCE}/tree/{commit}"),
                                         encoding="utf-8")
    toolkit, fonts = ROOT / "xboxrecomp", ROOT / "third_party" / "fonts"
    copies = {
        "the-found-expedition.txt": ROOT / "LICENSE",
        "xboxrecomp.txt": toolkit / "LICENSE",
        "xboxrecomp-NOTICE.txt": toolkit / "NOTICE",
        "LGPL-2.1.txt": toolkit / "LICENSES" / "LGPL-2.1.txt",
        "SDL3.txt": package.dependency(program, "sdl3") / "LICENSE.txt",
        "glslang.txt": package.dependency(program, "glslang") / "LICENSE.txt",
        "SPIRV-Cross.txt": package.dependency(program, "spirv_cross") / "LICENSE",
        "capstone.txt": package.dependency(program, "capstone") / "LICENSE.TXT",
        "capstone-LLVM.txt": package.dependency(program, "capstone") / "LICENSE_LLVM.TXT",
        "Patrick-Hand.txt": fonts / "hand-OFL.txt",
        "Skranji.txt": fonts / "heading-OFL.txt",
        "LLVM.txt": clang / "LICENSE.txt",
    }
    for name, source in copies.items():
        shutil.copyfile(source, folder / name)
    named = set(re.findall(r"[\w.-]+\.txt", (folder / "licenses.txt").read_text(encoding="utf-8")))
    if named != set(copies):
        raise SystemExit(f"packaging/android/licenses.txt and the texts differ: {sorted(named ^ set(copies))}")


def make_assets(program, clang):
    """What the translator reads, and the list LauncherActivity unpacks it by, whose first line changes with it."""
    assets = OUT / "assets"
    shutil.rmtree(assets, ignore_errors=True)
    write_licenses(assets / "licenses", program, clang)
    parts = assets / "translator"
    parts.mkdir(parents=True)
    translator.copy_sources(parts)
    shutil.copytree(clang / "include", parts / "clang" / "include")
    names = [path.relative_to(parts).as_posix() for path in files_below(parts)]
    digest = hashlib.sha256()
    for name in names:
        digest.update(name.encode() + b"\0" + (parts / name).read_bytes())
    (assets / "translator.txt").write_text("\n".join([digest.hexdigest(), *names]) + "\n", encoding="utf-8", newline="\n")
    return assets


def make_classes(home, program):
    classes = OUT / "classes"
    shutil.rmtree(classes, ignore_errors=True)
    classes.mkdir()
    platform = home / "platforms" / PLATFORM / "android.jar"
    sdl = program / "_deps" / "sdl3-src" / "android-project" / "app" / "src" / "main" / "java"
    sources = [path for path in files_below(sdl) + files_below(SOURCE / "java") if path.suffix == ".java"]
    run(java("javac"), "-nowarn", "-Xlint:none", "--release", "17", "-encoding", "UTF-8", "-cp", platform, "-d", classes, *sources)
    # d8 is a script, and the names of all classes are too long for one line of Windows.
    packed = OUT / "classes.jar"
    with zipfile.ZipFile(packed, "w") as jar:
        for path in files_below(classes):
            jar.write(path, path.relative_to(classes).as_posix())
    run(home / "build-tools" / TOOLS / f"d8{SCRIPT}", "--release", "--lib", platform, "--min-api", OLDEST, "--output", OUT, packed)
    return OUT / "classes.dex"


def keystore():
    """The key, and where apksigner finds the password."""
    if os.environ.get("FE_KEYSTORE"):
        path = Path(os.environ["FE_KEYSTORE"])
        return path, "env:FE_KEYSTORE_PASSWORD" if os.environ.get("FE_KEYSTORE_PASSWORD") else f"file:{path.with_suffix('.pass')}"
    path, password = OUT / "debug.jks", "android"
    if not path.exists():
        run(java("keytool"), "-genkeypair", "-keystore", path, "-storepass", password, "-keypass", password, "-alias", "debug",
            "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=Debug")
    return path, f"pass:{password}"


def pack(home, program, clang, args):
    tools = home / "build-tools" / TOOLS
    strip = next((home / "ndk" / NDK / "toolchains" / "llvm" / "prebuilt").glob(f"*/bin/llvm-strip{END}"))
    icons, compiled, draft = OUT / "res" / "mipmap-xxxhdpi", OUT / "res.zip", OUT / "draft.apk"
    icons.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(ROOT / "assets" / "launcher-256.png", icons / "ic_launcher.png")
    run(tools / f"aapt2{END}", "compile", "--dir", OUT / "res", "-o", compiled)
    draft.unlink(missing_ok=True)
    run(tools / f"aapt2{END}", "link", "-o", draft, "--manifest", SOURCE / "AndroidManifest.xml",
        "-I", home / "platforms" / PLATFORM / "android.jar", "-A", make_assets(program, clang), "--version-code", args.code,
        "--version-name", args.version, *([] if args.release else ["--debug-mode"]), compiled)
    libraries = OUT / "lib"
    shutil.rmtree(libraries, ignore_errors=True)
    libraries.mkdir()
    for path in (program / "bin" / "libmain.so", program / "bin" / "librecomp.so"):
        # With its functions' names a test tells more about a crash and to a profiler.
        run(strip, "--strip-unneeded" if args.release else "--strip-debug", "-o", libraries / path.name, path)
    shutil.copyfile(clang / "libllvm.so", libraries / "libllvm.so")
    with zipfile.ZipFile(draft, "a", zipfile.ZIP_DEFLATED, compresslevel=9) as apk:
        apk.write(make_classes(home, program), "classes.dex")
        for path in files_below(libraries):
            apk.write(path, f"lib/{ABI}/{path.name}")
    aligned, target = OUT / "aligned.apk", OUT / "the-found-expedition.apk"
    run(tools / f"zipalign{END}", "-f", "-P", "16", "4", draft, aligned)
    store, password = keystore()
    run(tools / f"apksigner{SCRIPT}", "sign", "--ks", store, "--ks-pass", password, "--out", target, aligned)
    aligned.unlink()
    draft.unlink()
    return target


def check(apk):
    """Everything has to be there, nothing of a game, and each library has to load with pages of 16 KB."""
    with zipfile.ZipFile(apk) as packed:
        names = set(packed.namelist())
        libraries = {f"lib/{ABI}/{name}" for name in ("libmain.so", "librecomp.so", "libllvm.so")}
        wanted = {*libraries, "classes.dex", "AndroidManifest.xml", "assets/translator.txt", "assets/licenses/licenses.txt"}
        listed = {f"assets/translator/{name}" for name in packed.read("assets/translator.txt").decode().splitlines()[1:]}
        if missing := (wanted | listed) - names:
            raise SystemExit(f"{apk} lacks {sorted(missing)[:5]}")
        if extra := {name for name in names if name.startswith("lib/")} - libraries:
            raise SystemExit(f"{apk} has libraries nobody knows: {sorted(extra)}")
        if strange := [name for name in names if name.lower().endswith((".xbe", ".iso", ".arc", ".xmv", ".xbx"))]:
            raise SystemExit(f"{apk} holds something of a game: {strange[:5]}")
        for name in sorted(libraries):
            with packed.open(name) as file:
                head = file.read(4096)
            start, = struct.unpack_from("<Q", head, 32)
            size, count = struct.unpack_from("<HH", head, 54)
            if head[:5] != b"\x7fELF\x02" or struct.unpack_from("<H", head, 18)[0] != 183:
                raise SystemExit(f"{name} is not for a 64-bit ARM processor.")
            for at in range(start, start + size * count, size):
                if struct.unpack_from("<I", head, at)[0] == 1 and struct.unpack_from("<Q", head, at + 48)[0] < 0x4000:
                    raise SystemExit(f"{name} does not load with pages of 16 KB.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--clang", type=Path, default=OUT / "clang")
    parser.add_argument("--version", default="dev")
    parser.add_argument("--code", type=int, default=1, help="a number that grows with every version")
    parser.add_argument("--release", action="store_true")
    parser.add_argument("--install", action="store_true")
    parser.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 4) * 3 // 4))
    args = parser.parse_args()
    if not (args.clang / "libllvm.so").is_file():
        raise SystemExit(f"No compiler for phones in {args.clang}: python tools/android_clang.py {args.clang}")
    home = sdk()
    OUT.mkdir(parents=True, exist_ok=True)
    target = pack(home, build_program(home, args.jobs), args.clang, args)
    check(target)
    print(f"{target}: {target.stat().st_size / 1e6:.0f} MB")
    if args.install:
        run(home / "platform-tools" / f"adb{END}", "install", "-r", target)


if __name__ == "__main__":
    main()
