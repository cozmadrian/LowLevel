# ==============================================================================
# Kerr Black-Hole Multi-Platform Makefile (Linux / macOS / Windows / Android)
# ==============================================================================
# Usage:
#   make                Build for the current host OS (linux / macos / windows)
#   make linux          Build native Linux binary (./Black_Hole)
#   make macos          Build macOS binary (./Black_Hole)
#   make windows        Build Windows binary (./Black_Hole.exe)
#   make android        Build & sign Android APK (./Black_Hole.apk)
#   make run            Build & run desktop binary
#   make run-highres    Build & run in continuous ALWAYS HIGH-RES GPU benchmark mode
#   make android-install Install Black_Hole.apk via ADB
#   make clean          Remove desktop build artifacts
#   make clean-all      Remove all build artifacts (desktop + android + cmake)
# ==============================================================================

CXX      ?= g++
CC       ?= gcc
CXXFLAGS ?= -Wall -Wextra -std=c++17 -O3
CFLAGS   ?= -O3

HEADERS   = Shaders.h ScreenQuad.h KerrCamera.h
BASE_INC  = -I./glad/include -I./include

# Host OS Detection
ifeq ($(OS),Windows_NT)
    HOST_OS := windows
else
    UNAME_S := $(shell uname -s)
    ifeq ($(UNAME_S),Darwin)
        HOST_OS := macos
    else
        HOST_OS := linux
    endif
endif

ifdef MSYSTEM
    USE_POSIX_SHELL := 1
else ifneq ($(OS),Windows_NT)
    USE_POSIX_SHELL := 1
endif

# ------------------------------------------------------------------------------
# Linux Configuration
# ------------------------------------------------------------------------------
LINUX_BUILD_DIR = build-linux
LINUX_TARGET    = Black_Hole
ifndef LINUX_CXX
    ifneq ($(HOST_OS),linux)
        LINUX_NEEDS_CROSS := 1
    endif
    LINUX_CXX := $(CXX)
endif
LINUX_CC       ?= $(CC)
LINUX_INC       = $(BASE_INC)
LINUX_LIBS      = -lglfw -lGL -ldl -lpthread -lm

# ------------------------------------------------------------------------------
# macOS Configuration (auto-detects MacPorts or Homebrew GLFW)
# ------------------------------------------------------------------------------
MACOS_BUILD_DIR = build-macos
MACOS_TARGET    = Black_Hole
ifndef MACOS_CXX
    ifneq ($(HOST_OS),macos)
        MACOS_NEEDS_CROSS := 1
    endif
    MACOS_CXX := $(CXX)
endif
MACOS_CC       ?= $(CC)
ifndef MAC_PREFIX
    ifneq ($(wildcard /opt/local/include/GLFW/glfw3.h),)
        MAC_PREFIX := /opt/local
    else ifneq ($(wildcard /opt/homebrew/include/GLFW/glfw3.h),)
        MAC_PREFIX := /opt/homebrew
    else
        MAC_PREFIX := /usr/local
    endif
endif
MACOS_INC  = $(BASE_INC) -I$(MAC_PREFIX)/include
MACOS_LIBS = -L$(MAC_PREFIX)/lib -lglfw -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo

# ------------------------------------------------------------------------------
# Windows Configuration (native MSYS2/MinGW or cross-compile via MinGW-w64)
# ------------------------------------------------------------------------------
WINDOWS_BUILD_DIR = build-windows
WINDOWS_TARGET    = Black_Hole.exe
ifeq ($(HOST_OS),windows)
    WIN_CXX ?= $(CXX)
    WIN_CC  ?= $(CC)
else
    WIN_CXX ?= x86_64-w64-mingw32-g++
    WIN_CC  ?= x86_64-w64-mingw32-gcc
endif

ifdef GLFW_DIR
    WIN_GLFW_INC = -I"$(GLFW_DIR)/include"
    WIN_GLFW_LIB = -L"$(GLFW_DIR)/lib" -L"$(GLFW_DIR)/lib-mingw-w64"
else ifdef MSYSTEM
    WIN_GLFW_INC := $(shell pkg-config --cflags glfw3 2>/dev/null)
    WIN_GLFW_LIB := $(shell pkg-config --libs glfw3 2>/dev/null)
else
    WIN_GLFW_INC =
    WIN_GLFW_LIB =
endif

WIN_INC = $(BASE_INC) $(WIN_GLFW_INC)
ifeq ($(strip $(WIN_GLFW_LIB)),)
    WIN_LIBS = -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
else
    WIN_LIBS = $(WIN_GLFW_LIB) -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
endif

# ------------------------------------------------------------------------------
# Android SDK / NDK Configuration
# ------------------------------------------------------------------------------
ifeq ($(HOST_OS),macos)
    DEFAULT_ANDROID_SDK := $(HOME)/Library/Android/sdk
    ANDROID_HOST_TAG    := darwin-x86_64
else ifeq ($(HOST_OS),windows)
    DEFAULT_ANDROID_SDK := $(LOCALAPPDATA)/Android/Sdk
    ANDROID_HOST_TAG    := windows-x86_64
else
    DEFAULT_ANDROID_SDK := $(HOME)/Android/Sdk
    ANDROID_HOST_TAG    := linux-x86_64
endif

ANDROID_SDK         ?= $(DEFAULT_ANDROID_SDK)
ANDROID_NDK         ?= $(lastword $(sort $(wildcard $(ANDROID_SDK)/ndk/*)))
ANDROID_BUILD_TOOLS ?= $(lastword $(sort $(wildcard $(ANDROID_SDK)/build-tools/*)))
ANDROID_PLATFORM    ?= $(lastword $(sort $(wildcard $(ANDROID_SDK)/platforms/android-*)))
ANDROID_API         ?= 24
ANDROID_TARGET_API  ?= 34
ANDROID_ABIS        ?= arm64-v8a armeabi-v7a x86_64

ANDROID_TOOLCHAIN    = $(ANDROID_NDK)/toolchains/llvm/prebuilt/$(ANDROID_HOST_TAG)
ANDROID_GLUE_DIR     = $(ANDROID_NDK)/sources/android/native_app_glue
ANDROID_BUILD_DIR    = build-android
ANDROID_APK_OUT      = Black_Hole.apk
ANDROID_KEYSTORE     = $(ANDROID_BUILD_DIR)/debug.keystore

AAPT2                = $(ANDROID_BUILD_TOOLS)/aapt2
ZIPALIGN             = $(ANDROID_BUILD_TOOLS)/zipalign
APKSIGNER            = $(ANDROID_BUILD_TOOLS)/apksigner
ADB                  = $(ANDROID_SDK)/platform-tools/adb

ANDROID_CXXFLAGS     = -Wall -Wextra -std=c++17 -O3 -fPIC -D__ANDROID__ -I./include -I$(ANDROID_GLUE_DIR)
ANDROID_CFLAGS       = -O3 -fPIC -I$(ANDROID_GLUE_DIR)
ANDROID_LDFLAGS      = -shared -Wl,-soname,libblackhole.so -u ANativeActivity_onCreate -Wl,-z,max-page-size=16384 \
                       -static-libstdc++ -landroid -lEGL -lGLESv3 -llog -lm

# ==============================================================================
# Primary Platform Targets
# ==============================================================================
.PHONY: all linux macos windows android apk run run-highres android-install clean android-clean clean-all help \
        linux-check macos-check windows-check android-check

all: $(HOST_OS)

help:
	@echo "Kerr Black-Hole Unified Build System"
	@echo "  make              - Build for current OS (detected: $(HOST_OS))"
	@echo "  make linux        - Build Linux executable ($(LINUX_TARGET))"
	@echo "  make macos        - Build macOS executable ($(MACOS_TARGET))"
	@echo "  make windows      - Build Windows executable ($(WINDOWS_TARGET))"
	@echo "  make android      - Build & sign Android APK ($(ANDROID_APK_OUT))"
	@echo "  make run          - Build & launch native desktop executable"
	@echo "  make run-highres  - Build & launch in ALWAYS HIGH-RES GPU benchmark mode"
	@echo "  make android-install - Install $(ANDROID_APK_OUT) to device via ADB"
	@echo "  make clean        - Remove desktop build artifacts"
	@echo "  make clean-all    - Remove all desktop, Android, and CMake artifacts"

# --- Linux Rules ---
linux: $(LINUX_BUILD_DIR)/$(LINUX_TARGET)
	@cp $(LINUX_BUILD_DIR)/$(LINUX_TARGET) ./$(LINUX_TARGET)

linux-check:
ifdef LINUX_NEEDS_CROSS
	@echo "ERROR: 'make linux' requires running on Linux or setting a Linux cross-compiler (LINUX_CXX=...)." && exit 1
endif
	@command -v "$(LINUX_CXX)" >/dev/null 2>&1 || (echo "ERROR: Linux compiler '$(LINUX_CXX)' not found." && exit 1)

$(LINUX_BUILD_DIR)/main.o: main.cc $(HEADERS) | linux-check
	@mkdir -p $(LINUX_BUILD_DIR)
	$(LINUX_CXX) $(CXXFLAGS) $(LINUX_INC) -c main.cc -o $@

$(LINUX_BUILD_DIR)/glad.o: glad/src/glad.c | linux-check
	@mkdir -p $(LINUX_BUILD_DIR)
	$(LINUX_CC) $(CFLAGS) $(BASE_INC) -c glad/src/glad.c -o $@

$(LINUX_BUILD_DIR)/$(LINUX_TARGET): $(LINUX_BUILD_DIR)/main.o $(LINUX_BUILD_DIR)/glad.o
	$(LINUX_CXX) $(CXXFLAGS) $^ -o $@ $(LINUX_LIBS)

# --- macOS Rules ---
macos: $(MACOS_BUILD_DIR)/$(MACOS_TARGET)
	@cp $(MACOS_BUILD_DIR)/$(MACOS_TARGET) ./$(MACOS_TARGET)

macos-check:
ifdef MACOS_NEEDS_CROSS
	@echo "ERROR: 'make macos' requires macOS or setting a macOS cross-compiler (MACOS_CXX=...)." && exit 1
endif
	@command -v "$(MACOS_CXX)" >/dev/null 2>&1 || (echo "ERROR: macOS compiler '$(MACOS_CXX)' not found." && exit 1)

$(MACOS_BUILD_DIR)/main.o: main.cc $(HEADERS) | macos-check
	@mkdir -p $(MACOS_BUILD_DIR)
	$(MACOS_CXX) $(CXXFLAGS) $(MACOS_INC) -c main.cc -o $@

$(MACOS_BUILD_DIR)/glad.o: glad/src/glad.c | macos-check
	@mkdir -p $(MACOS_BUILD_DIR)
	$(MACOS_CC) $(CFLAGS) $(BASE_INC) -c glad/src/glad.c -o $@

$(MACOS_BUILD_DIR)/$(MACOS_TARGET): $(MACOS_BUILD_DIR)/main.o $(MACOS_BUILD_DIR)/glad.o
	$(MACOS_CXX) $(CXXFLAGS) $^ -o $@ $(MACOS_LIBS)

# --- Windows Rules ---
windows: $(WINDOWS_BUILD_DIR)/$(WINDOWS_TARGET)
ifdef USE_POSIX_SHELL
	@cp $(WINDOWS_BUILD_DIR)/$(WINDOWS_TARGET) ./$(WINDOWS_TARGET)
else
	@copy /Y $(WINDOWS_BUILD_DIR)\$(WINDOWS_TARGET) $(WINDOWS_TARGET) >NUL
endif

windows-check:
ifdef USE_POSIX_SHELL
	@command -v "$(WIN_CXX)" >/dev/null 2>&1 || (echo "ERROR: Windows compiler '$(WIN_CXX)' not found. On Windows use MSYS2/MinGW or build_windows.bat; on Linux/macOS install mingw-w64 and pass GLFW_DIR=..." && exit 1)
else
	@where $(WIN_CXX) >NUL 2>&1 || (echo ERROR: Compiler '$(WIN_CXX)' not found. Run inside MSYS2/MinGW or use build_windows.bat && exit 1)
endif

$(WINDOWS_BUILD_DIR)/main.o: main.cc $(HEADERS) | windows-check
ifdef USE_POSIX_SHELL
	@mkdir -p $(WINDOWS_BUILD_DIR)
else
	@if not exist $(WINDOWS_BUILD_DIR) mkdir $(WINDOWS_BUILD_DIR)
endif
	$(WIN_CXX) $(CXXFLAGS) $(WIN_INC) -c main.cc -o $@

$(WINDOWS_BUILD_DIR)/glad.o: glad/src/glad.c | windows-check
ifdef USE_POSIX_SHELL
	@mkdir -p $(WINDOWS_BUILD_DIR)
else
	@if not exist $(WINDOWS_BUILD_DIR) mkdir $(WINDOWS_BUILD_DIR)
endif
	$(WIN_CC) $(CFLAGS) $(BASE_INC) -c glad/src/glad.c -o $@

$(WINDOWS_BUILD_DIR)/$(WINDOWS_TARGET): $(WINDOWS_BUILD_DIR)/main.o $(WINDOWS_BUILD_DIR)/glad.o
	$(WIN_CXX) $(CXXFLAGS) $^ -o $@ $(WIN_LIBS)

# --- Run Shortcuts (Host Desktop) ---
ifeq ($(HOST_OS),windows)
    RUN_BIN := $(WINDOWS_TARGET)
else
    RUN_BIN := ./Black_Hole
endif

run: $(HOST_OS)
	$(RUN_BIN)

run-highres: $(HOST_OS)
	$(RUN_BIN) --always-high-res

# --- Clean Rules ---
clean:
ifdef USE_POSIX_SHELL
	rm -rf $(LINUX_BUILD_DIR) $(MACOS_BUILD_DIR) $(WINDOWS_BUILD_DIR) Black_Hole.o glad.o Black_Hole Black_Hole.exe
else
	-if exist $(LINUX_BUILD_DIR) rmdir /S /Q $(LINUX_BUILD_DIR)
	-if exist $(MACOS_BUILD_DIR) rmdir /S /Q $(MACOS_BUILD_DIR)
	-if exist $(WINDOWS_BUILD_DIR) rmdir /S /Q $(WINDOWS_BUILD_DIR)
	-del /Q Black_Hole.o glad.o Black_Hole Black_Hole.exe 2>NUL
endif

android-clean:
ifdef USE_POSIX_SHELL
	rm -rf $(ANDROID_BUILD_DIR) $(ANDROID_APK_OUT) $(ANDROID_APK_OUT).idsig
else
	-if exist $(ANDROID_BUILD_DIR) rmdir /S /Q $(ANDROID_BUILD_DIR)
	-del /Q $(ANDROID_APK_OUT) $(ANDROID_APK_OUT).idsig 2>NUL
endif

clean-all: clean android-clean
ifdef USE_POSIX_SHELL
	rm -rf build build-win
else
	-if exist build rmdir /S /Q build
	-if exist build-win rmdir /S /Q build-win
endif

# ==============================================================================
# Android APK Compilation Rules
# ==============================================================================
android: $(ANDROID_APK_OUT)
apk: android

android-check:
	@test -d "$(ANDROID_NDK)" || (echo "ERROR: Android NDK not found under $(ANDROID_SDK)/ndk (override ANDROID_NDK=...)" && exit 1)
	@test -x "$(AAPT2)" || (echo "ERROR: aapt2 not found under $(ANDROID_SDK)/build-tools (override ANDROID_BUILD_TOOLS=...)" && exit 1)
	@test -f "$(ANDROID_PLATFORM)/android.jar" || (echo "ERROR: android.jar not found under $(ANDROID_SDK)/platforms (override ANDROID_PLATFORM=...)" && exit 1)
	@test -x "$(ANDROID_TOOLCHAIN)/bin/aarch64-linux-android$(ANDROID_API)-clang++" || (echo "ERROR: NDK clang++ toolchain not found at $(ANDROID_TOOLCHAIN)" && exit 1)

define BUILD_ABI_RULES
ANDROID_SO_FILES += $(ANDROID_BUILD_DIR)/apk_root/lib/$(1)/libblackhole.so

ifeq ($(1),arm64-v8a)
TARGET_TRIPLE_$(1) = aarch64-linux-android$(ANDROID_API)
else ifeq ($(1),armeabi-v7a)
TARGET_TRIPLE_$(1) = armv7a-linux-androideabi$(ANDROID_API)
else ifeq ($(1),x86_64)
TARGET_TRIPLE_$(1) = x86_64-linux-android$(ANDROID_API)
else ifeq ($(1),x86)
TARGET_TRIPLE_$(1) = i686-linux-android$(ANDROID_API)
endif

$(ANDROID_BUILD_DIR)/$(1)/main.o: main.cc $(HEADERS) | android-check
	@mkdir -p $(ANDROID_BUILD_DIR)/$(1)
	$$(ANDROID_TOOLCHAIN)/bin/$$(TARGET_TRIPLE_$(1))-clang++ $$(ANDROID_CXXFLAGS) -c main.cc -o $$@

$(ANDROID_BUILD_DIR)/$(1)/native_app_glue.o: $$(ANDROID_GLUE_DIR)/android_native_app_glue.c | android-check
	@mkdir -p $(ANDROID_BUILD_DIR)/$(1)
	$$(ANDROID_TOOLCHAIN)/bin/$$(TARGET_TRIPLE_$(1))-clang $$(ANDROID_CFLAGS) -c $$< -o $$@

$(ANDROID_BUILD_DIR)/apk_root/lib/$(1)/libblackhole.so: $(ANDROID_BUILD_DIR)/$(1)/main.o $(ANDROID_BUILD_DIR)/$(1)/native_app_glue.o
	@mkdir -p $$(dir $$@)
	$$(ANDROID_TOOLCHAIN)/bin/$$(TARGET_TRIPLE_$(1))-clang++ $$^ -o $$@ $$(ANDROID_LDFLAGS)
endef

$(foreach abi,$(ANDROID_ABIS),$(eval $(call BUILD_ABI_RULES,$(abi))))

$(ANDROID_KEYSTORE):
	@mkdir -p $(ANDROID_BUILD_DIR)
	keytool -genkeypair -v -keystore $(ANDROID_KEYSTORE) -storepass android \
		-alias androiddebugkey -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
		-dname "CN=Android Debug,O=Android,C=US"

ANDROID_SHADER_FILES = $(wildcard shaders/*.glsl)
ANDROID_SKYBOX_FILES = $(wildcard assets/skybox_milkyway/*.jpg assets/skybox_starmap/*.jpg)

$(ANDROID_APK_OUT): $(ANDROID_SO_FILES) $(ANDROID_KEYSTORE) android/AndroidManifest.xml android/res/values/strings.xml $(ANDROID_SHADER_FILES) $(ANDROID_SKYBOX_FILES)
	@rm -rf $(ANDROID_BUILD_DIR)/apk_assets $(ANDROID_BUILD_DIR)/res.zip $(ANDROID_BUILD_DIR)/unaligned.apk $(ANDROID_BUILD_DIR)/aligned.apk
	@mkdir -p $(ANDROID_BUILD_DIR)/apk_assets/shaders $(ANDROID_BUILD_DIR)/apk_assets/assets/skybox_milkyway $(ANDROID_BUILD_DIR)/apk_assets/assets/skybox_starmap
	@cp shaders/*.glsl $(ANDROID_BUILD_DIR)/apk_assets/shaders/
	@cp assets/skybox_milkyway/*.jpg $(ANDROID_BUILD_DIR)/apk_assets/assets/skybox_milkyway/
	@cp assets/skybox_starmap/*.jpg $(ANDROID_BUILD_DIR)/apk_assets/assets/skybox_starmap/
	$(AAPT2) compile --dir android/res -o $(ANDROID_BUILD_DIR)/res.zip
	$(AAPT2) link -o $(ANDROID_BUILD_DIR)/unaligned.apk \
		-I $(ANDROID_PLATFORM)/android.jar \
		--manifest android/AndroidManifest.xml \
		$(ANDROID_BUILD_DIR)/res.zip \
		-A $(ANDROID_BUILD_DIR)/apk_assets \
		--min-sdk-version $(ANDROID_API) \
		--target-sdk-version $(ANDROID_TARGET_API)
	cd $(ANDROID_BUILD_DIR)/apk_root && zip -0 -q -r ../unaligned.apk lib
	$(ZIPALIGN) -f -p 4 $(ANDROID_BUILD_DIR)/unaligned.apk $(ANDROID_BUILD_DIR)/aligned.apk
	$(APKSIGNER) sign --ks $(ANDROID_KEYSTORE) --ks-pass pass:android --key-pass pass:android \
		--ks-key-alias androiddebugkey --out $(ANDROID_APK_OUT) $(ANDROID_BUILD_DIR)/aligned.apk
	$(APKSIGNER) verify $(ANDROID_APK_OUT)
	@echo "Built and signed $(ANDROID_APK_OUT) for ABIs: $(ANDROID_ABIS)"

android-install: $(ANDROID_APK_OUT)
	$(ADB) install -r $(ANDROID_APK_OUT)
