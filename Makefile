# Shortcuts for the CMake build. Run them inside `nix-shell`, or anywhere
# Qt 6, libpulse and CMake are installed.
#
#   make                  configure (first time) and build
#   make test             build and run all tests
#   make run              start the app (ARGS="--port /dev/ttyUSB0")
#   make run-sim          start the app on the firmware's native64 simulator
#   make help             all targets and variables

BUILD_DIR  ?= build
BUILD_TYPE ?= Debug
GENERATOR  ?= $(if $(shell command -v ninja 2>/dev/null),Ninja,Unix Makefiles)
PREFIX     ?= /usr/local
# the firmware's simulator, for run-sim and the end-to-end tests
SIM_ELF    ?= $(abspath ../Mixeer/firmware/bin/native64/mixeer.elf)
ASAN_DIR   ?= build-asan
ARGS       ?=

APP := $(BUILD_DIR)/src/app/mixeer-companion

CMAKE_FLAGS := -G "$(GENERATOR)" \
               -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
               -DCMAKE_INSTALL_PREFIX=$(PREFIX) \
               -DMIXEER_SIM_ELF=$(SIM_ELF)

# Qt logs to the journal when stderr isn't a terminal; tests should show it
export QT_FORCE_STDERR_LOGGING := 1

.PHONY: all build configure test run run-sim install asan clean distclean help

all: build

# configure once; CMake re-runs itself when CMakeLists.txt files change
$(BUILD_DIR)/CMakeCache.txt:
	cmake -S . -B $(BUILD_DIR) $(CMAKE_FLAGS)

configure: ## (re)configure, e.g. after changing BUILD_TYPE or PREFIX
	cmake -S . -B $(BUILD_DIR) $(CMAKE_FLAGS)

build: $(BUILD_DIR)/CMakeCache.txt ## build the app and the tests
	cmake --build $(BUILD_DIR)

test: build ## run all tests (simulator / PulseAudio tests skip if missing)
	ctest --test-dir $(BUILD_DIR) --output-on-failure

run: build ## start the app; pass options with ARGS="..."
	$(APP) $(ARGS)

run-sim: build ## start the app connected to the simulator (SIM_ELF)
	@test -x "$(SIM_ELF)" || { echo "no simulator at $(SIM_ELF): make -C firmware BOARD=native64 all in the firmware repository, or set SIM_ELF"; exit 1; }
	$(APP) --sim "$(SIM_ELF)" $(ARGS)

install: build ## install the app under PREFIX
	cmake --install $(BUILD_DIR)

asan: ## build and run the tests with AddressSanitizer + UBSan (in ASAN_DIR)
	cmake -S . -B $(ASAN_DIR) $(CMAKE_FLAGS) -DCMAKE_BUILD_TYPE=Debug \
	      "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer"
	cmake --build $(ASAN_DIR)
	ctest --test-dir $(ASAN_DIR) --output-on-failure

clean: ## remove build outputs, keep the configuration
	@if [ -f $(BUILD_DIR)/CMakeCache.txt ]; then cmake --build $(BUILD_DIR) --target clean; fi

distclean: ## remove the build directories
	rm -rf $(BUILD_DIR) $(ASAN_DIR)

help: ## this list
	@echo "Targets:"
	@grep -E '^[a-z-]+:.*## ' $(MAKEFILE_LIST) | sed -E 's/^([a-z-]+):.*## (.*)/  \1\t\2/' | expand -t 14
	@echo
	@echo "Variables (current value):"
	@echo "  BUILD_DIR   $(BUILD_DIR)"
	@echo "  BUILD_TYPE  $(BUILD_TYPE)"
	@echo "  GENERATOR   $(GENERATOR)"
	@echo "  PREFIX      $(PREFIX)"
	@echo "  SIM_ELF     $(SIM_ELF)"
	@echo "  ARGS        $(ARGS)"
