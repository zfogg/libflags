CMAKE_UTILS_DEFAULT_BUILD_TYPE := Release
include deps/cmake-utils/make/cmake.mk

SOURCES := $(shell git ls-files '*.c' '*.h')

.PHONY: help docs format format-check

help:
	@echo 'Targets: all build configure reconfigure test install uninstall clean distclean rebuild docs format format-check help'
	@echo 'Options: DEBUG=$(DEBUG) RELEASE=$(RELEASE) BUILD_TYPE=$(BUILD_TYPE) BUILD_DIR=$(BUILD_DIR) PREFIX=$(PREFIX) DESTDIR=$(DESTDIR) JOBS=$(JOBS) CMAKE_ARGS=...'

docs:
	uv run --with-requirements docs/requirements.txt sphinx-build --keep-going -b html docs docs/_build/html

format:
	clang-format -i $(SOURCES)

format-check:
	clang-format --dry-run --Werror $(SOURCES)
