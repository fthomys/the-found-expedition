# Setup

You need your own disc of the Xbox game as an image: the German, the
European or the US one, or several. Put the `.iso` files into `orig/`, where they can
lie side by side: `make run GAME=usa` picks one.

```
git clone --recurse-submodules https://github.com/fthomys/the-found-expedition.git
cd the-found-expedition
make deps
```

`make deps` (`tools/deps.py`) recognises the system and installs the rest;
`python tools/deps.py --list` only shows what it would do.

| System | Needed before | What it installs |
|---|---|---|
| Windows | Python 3.10 or newer, GNU Make, Visual Studio 2022 or newer with "Desktop development with C++" and "C++ Clang tools for Windows" | the Python package `capstone`; says so if a part of Visual Studio is missing |
| Linux | Python 3.10 or newer, GNU Make, Git | the compilers, CMake, Ninja and the headers for the toolkit and SDL3, as far as they are missing, with the package manager of Debian, Ubuntu, Fedora or Arch; `capstone` in `.venv`, and a newer CMake there if the system's is older than 3.28 |
| Read-only Linux: Aurora, Bazzite, Silverblue, SteamOS, openSUSE Aeon and others | Distrobox; many bring it along, Silverblue does not | only `capstone` in `.venv` if every package is there already; otherwise a container `the-found-expedition` with the packages of Fedora, and `make` and `make run` then work in it by themselves |
| macOS | Xcode's command line tools, Python 3.10 or newer, Homebrew | CMake, Ninja and OpenSSL; `capstone` in `.venv`. The build takes OpenSSL from Homebrew's link in `opt/`, which a Homebrew update leaves in place |

Without GNU Make on the system, `python3 tools/deps.py` does the same as
`make deps`.

The graphics card needs a driver for Vulkan, Direct3D 12 or Metal. On Linux
the game runs up to the menu, on a Mac with Apple silicon it shows the films and
the menu and loads levels; the
[roadmap](../roadmap.md#4-linux-and-macos) says what is still missing.
