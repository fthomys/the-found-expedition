# The Found Expedition: Pitfall: The Lost Expedition (Xbox) recompilation.
#
#   make deps        install what building needs, on Windows, macOS and Linux
#   make             unpack the discs in orig/, translate them to C and build
#   make run         build and start the game, GAME=usa picks the version and
#                    ARGS="--window-size 3" passes options on
#   make launcher    build only the program and open its launcher, with the discs
#                    that are translated here already
#   make test        a run without a window for every version, with a report
#   make translate   build the translator, unpack and translate, into gen/
#   make report      the numbers for docs/coverage.md
#   make check       links, dashes and tracked files
#   make clean       remove build/, make clean-gen removes gen/ with the libraries
#
# Put the image of your disc into orig/ first; several versions can lie side
# by side. On Windows this works from any shell.

# germany, france, europe or usa; empty means every version found
GAME ?=
# A compiler can take several hundred MB on the larger generated files
JOBS ?=
# A disc image outside orig/
ISO ?=
# release or abi-check
PRESET ?= release
SECONDS ?= 60
ARGS ?=

ifeq ($(OS),Windows_NT)
PYTHON ?= python
EXE := .exe
else
# make deps puts the Python packages into .venv
PYTHON ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
# Where make deps had to make a container, everything happens in there
ifneq ($(wildcard .box),)
ifeq ($(wildcard /run/.containerenv),)
BOX := distrobox enter --name the-found-expedition --
endif
endif
endif

VERSIONS := $(patsubst orig/%/default.xbe,%,$(wildcard orig/*/default.xbe))
PLAY := $(or $(GAME),$(firstword $(VERSIONS)))
# The recipes also run in cmd.exe, which has no rm
REMOVE = $(PYTHON) -c "import shutil, sys; [shutil.rmtree(d, ignore_errors=True) for d in sys.argv[1:]]"

.PHONY: all deps translate run launcher test report check clean clean-gen help

all: translate
	$(BOX) $(PYTHON) tools/build.py --preset $(PRESET) $(if $(JOBS),-j $(JOBS)) $(GAME)

deps:
	$(if $(filter Windows_NT,$(OS)),$(PYTHON),python3) tools/deps.py

translate:
	$(BOX) $(PYTHON) tools/build.py --program --preset $(PRESET) $(if $(JOBS),-j $(JOBS))
	@$(BOX) $(PYTHON) tools/recompile.py $(if $(ISO),--iso "$(ISO)") $(GAME)

run: all
	$(BOX) "build/$(PRESET)/bin/the-found-expedition$(EXE)" --game orig/$(PLAY) $(ARGS)

launcher:
	$(BOX) $(PYTHON) tools/build.py --program --preset $(PRESET) $(if $(JOBS),-j $(JOBS))
	$(BOX) "build/$(PRESET)/bin/the-found-expedition$(EXE)" --home . $(ARGS)

test: all
	$(BOX) $(PYTHON) tools/run.py --preset $(PRESET) --seconds $(SECONDS) $(or $(GAME),$(VERSIONS)) $(ARGS)

report: translate
	$(BOX) $(PYTHON) tools/coverage.py

check:
	$(PYTHON) tools/check.py

clean:
	$(REMOVE) build

clean-gen:
	$(REMOVE) gen

help:
	@$(PYTHON) -c "import itertools; print(*(l[2:].rstrip() for l in itertools.takewhile(lambda l: l[0] == '#', open('Makefile'))), sep=chr(10))"
