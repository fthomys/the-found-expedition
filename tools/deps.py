"""Install what building the game needs: python tools/deps.py, or make deps.

    python tools/deps.py            install
    python tools/deps.py --list     only print the commands

Linux (Debian, Ubuntu, Fedora, Arch and their relatives): what is missing,
through the system's package manager, which asks for the password. macOS: through
Homebrew. Both get a Python environment in .venv, which make uses by itself, with
a newer CMake if the system's is too old. Windows: the Python package, and a word
on what else is missing.

Read-only systems (Aurora, Bazzite, Silverblue, SteamOS, openSUSE Aeon and so on):
nothing more when all packages are there. Otherwise a Distrobox container of
Fedora with the packages in it; the file .box then tells the Makefile to build and
play in there.
"""

import errno
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CMAKE_NEEDED = (3, 28)
# The Makefile uses the same name, and the box only while the marker is there.
BOX = "the-found-expedition"
BOX_MARKER = ROOT / ".box"
BOX_IMAGE = "registry.fedoraproject.org/fedora-toolbox:45"

# The toolkit links OpenSSL. SDL3 is built from source and leaves out every part
# of the system whose headers are missing.
LINUX = {
    "debian": (["sudo", "apt-get", "install", "-y"], """
        build-essential clang lld git cmake ninja-build pkg-config python3-venv
        libssl-dev libgl1-mesa-dev
        libvulkan1 mesa-vulkan-drivers
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev
        libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev libdecor-0-dev
        libegl1-mesa-dev libdrm-dev libgbm-dev libasound2-dev libpulse-dev
        libpipewire-0.3-dev libudev-dev libdbus-1-dev"""),
    "fedora": (["sudo", "dnf", "install", "-y"], """
        gcc gcc-c++ clang lld make git cmake ninja-build pkgconf-pkg-config python3
        openssl-devel mesa-libGL-devel
        vulkan-loader mesa-vulkan-drivers
        libX11-devel libXext-devel libXrandr-devel libXcursor-devel libXfixes-devel
        libXi-devel libXScrnSaver-devel libXtst-devel libxkbcommon-devel wayland-devel
        wayland-protocols-devel libdecor-devel mesa-libEGL-devel libdrm-devel
        mesa-libgbm-devel alsa-lib-devel pulseaudio-libs-devel pipewire-devel
        systemd-devel dbus-devel"""),
    "arch": (["sudo", "pacman", "-S", "--needed", "--noconfirm"], """
        base-devel clang lld git cmake ninja python openssl
        vulkan-icd-loader libx11 libxext libxrandr libxcursor libxfixes libxi libxss
        libxtst libxkbcommon wayland wayland-protocols libdecor mesa libdrm alsa-lib
        libpulse pipewire dbus"""),
}
MACOS = ["cmake", "ninja", "openssl"]


def os_release():
    path = Path("/etc/os-release")
    text = path.read_text() if path.exists() else ""
    return dict(re.findall(r'^([A-Z_]+)="?([^"\n]*)"?$', text, re.MULTILINE))


def system_name():
    if sys.platform == "win32":
        return f"Windows {platform.release()}"
    if sys.platform == "darwin":
        return f"macOS {platform.mac_ver()[0]}, {platform.machine()}"
    name = os_release().get("PRETTY_NAME", "Linux")
    return f"{name}, read-only" if is_read_only() else name


def linux_family(release):
    names = f"{release.get('ID', '')} {release.get('ID_LIKE', '')}".split()
    relatives = {"debian": {"debian", "ubuntu"}, "arch": {"arch", "archlinux"},
                 "fedora": {"fedora", "rhel", "centos"}}
    return next((family for family, ids in relatives.items() if ids & set(names)), None)


def is_read_only():
    if Path("/run/.containerenv").exists() or Path("/.dockerenv").exists():
        return False
    if Path("/run/ostree-booted").exists():
        return True
    # A read-only file system says so before anyone asks about permissions.
    probe = "/usr/.the-found-expedition"
    try:
        os.mkdir(probe)
        os.rmdir(probe)
    except OSError as error:
        return error.errno == errno.EROFS
    return False


def is_installed(family, package):
    if family == "debian":
        query = ["dpkg-query", "-W", "-f", "${db:Status-Status}", package]
    elif family == "arch":
        query = ["pacman", "-T", package]
    else:
        query = ["rpm", "-q", "--whatprovides", package]
    result = subprocess.run(query, capture_output=True, text=True)
    return result.returncode == 0 and (family != "debian" or result.stdout == "installed")


def install_commands(family, packages):
    if not packages:
        return []
    refresh = [["sudo", "apt-get", "update"]] if family == "debian" else []
    return [*refresh, [*LINUX[family][0], *packages]]


def box_commands():
    nvidia = ["--nvidia"] if Path("/proc/driver/nvidia/version").exists() else []
    return [["distrobox", "create", "--yes", "--name", BOX, "--image", BOX_IMAGE, *nvidia],
            ["distrobox", "enter", "--name", BOX, "--", "bash", "-c",
             "sudo dnf install -y python3 && python3 tools/deps.py"]]


def cmake_is_new_enough():
    cmake = shutil.which("cmake")
    if not cmake:
        return False
    version = subprocess.run([cmake, "--version"], capture_output=True, text=True).stdout
    found = re.search(r"(\d+)\.(\d+)", version)
    return bool(found) and tuple(map(int, found.groups())) >= CMAKE_NEEDED


def run(command, listing):
    print("$ " + shlex.join(map(str, command)), flush=True)
    if not listing and subprocess.run(command, cwd=ROOT).returncode:
        sys.exit("That failed. Fix it and run this again; what is installed stays.")


def make_box(listing):
    if not shutil.which("distrobox"):
        sys.exit("This system is read-only, so the packages need a container.\n"
                 "Install Distrobox first, then run this again: https://distrobox.it")
    for command in box_commands():
        run(command, listing)
    if not listing:
        BOX_MARKER.touch()


def install_unix(listing):
    if sys.platform == "darwin":
        # Homebrew builds from source what it has no package for, as on Macs with Intel.
        missing = [name for name in MACOS if subprocess.run(["brew", "--prefix", "--installed", name],
                                                            capture_output=True).returncode]
        commands = [["brew", "install", *missing]] if missing else []
    else:
        family, read_only = linux_family(os_release()), is_read_only()
        if not family and read_only:
            return make_box(listing)
        if not family:
            sys.exit("Unknown Linux. Install these by hand, under the names it has for them:\n"
                     + " ".join(LINUX["debian"][1].split()))
        packages = [p for p in LINUX[family][1].split() if not is_installed(family, p)]
        print("Missing: " + " ".join(packages) if packages else "All packages are there.")
        if read_only and packages:
            return make_box(listing)
        if read_only and not listing:
            BOX_MARKER.unlink(missing_ok=True)
        commands = install_commands(family, packages)
    for command in commands:
        run(command, listing)

    # One made by another Python, such as the box's, has no pip for this one.
    python = ROOT / ".venv" / "bin" / "python"
    if not python.exists() or subprocess.run([python, "-c", "import pip"],
                                             capture_output=True).returncode:
        run([sys.executable, "-m", "venv", ".venv"], listing)
    wanted = ["capstone"] if cmake_is_new_enough() else ["capstone", "cmake"]
    run([python, "-m", "pip", "install", "--quiet", *wanted], listing)


def install_windows(listing):
    run([sys.executable, "-m", "pip", "install", "--quiet", "capstone"], listing)
    installer = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio" / "Installer"
    studio = installer / "vswhere.exe"
    wanted = {"Microsoft.VisualStudio.Component.VC.Tools.x86.x64": "Desktop development with C++",
              "Microsoft.VisualStudio.Component.VC.Llvm.Clang": "C++ Clang tools for Windows"}
    missing = [title for component, title in wanted.items() if not studio.exists() or not subprocess.run(
        [studio, "-latest", "-products", "*", "-property", "installationPath",
         "-requires", component], capture_output=True, text=True).stdout.strip()]
    if missing:
        print(f'Missing: Visual Studio with {" and ".join(f"{chr(34)}{m}{chr(34)}" for m in missing)}, '
              "from https://visualstudio.microsoft.com/downloads/")


def main():
    listing = "--list" in sys.argv[1:]
    if sys.version_info < (3, 10):
        sys.exit(f"Python 3.10 or newer is needed, this is {platform.python_version()}.")
    print(f"System: {system_name()}")
    if not (ROOT / "xboxrecomp" / "tools").exists():
        run(["git", "submodule", "update", "--init", "--recursive"], listing)
    install_windows(listing) if sys.platform == "win32" else install_unix(listing)
    print("Ready. Put the image of your disc into orig/, then run make.")


if __name__ == "__main__":
    main()
