export PATH := $(CURDIR)/.venv/bin:$(PATH)

.PHONY: help build test check device release web size

help:
	@printf '%s\n' \
	  'build    Configure and build dev (simulator and host tests).' \
	  'test     Build and run the fast CTest label, not the full suite or firmware checks.' \
	  'check    Check formatting, source rules and artifact tools; missing tools fail.' \
	  'device   Configure and build the firmware with developer Diagnostics controls.' \
	  'release  Configure and build the firmware with basic Diagnostics only.' \
	  'web      Configure and build the raw-wasm theme preview.' \
	  'size     Build and report the default device memory regions.' \
	  'Host: CMake 3.25+, C and C++20 compilers, and SDL2.' \
	  'Checks: .venv/bin/python with tools/requirements-dev.txt (pinned formatter).' \
	  'Device: arm-none-eabi-gcc/g++ with newlib on PATH (CI: xPack 15.2.1-1.1).' \
	  'Web: Clang, LLD and LLVM tools on PATH.'

build:
	cmake --preset dev
	cmake --build --preset dev

test:
	cmake --preset dev
	cmake --build --preset dev --target echo_fast_tests
	ctest --test-dir build/dev --output-on-failure --no-tests=error -L fast

check:
	cmake --preset dev
	cmake --build --preset dev --target echo_project_checks

device:
	cmake --preset device
	cmake --build --preset device

release:
	cmake --preset release
	cmake --build --preset release

web:
	cmake --preset web
	cmake --build --preset web

size:
	cmake --preset device
	cmake --build --preset device --target echo_size_report
