# 1. Compiler & Flags Configuration
CXX      = g++
CC       = gcc
CXXFLAGS = -Wall -Wextra -std=c++17 -O3
CFLAGS   = -O3

# 2. Desktop Includes & Libraries (GLFW, OpenGL, GLAD)
GLAD_INC = -I./glad/include
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
    MAC_PREFIX ?= /opt/local
    INC_FLAGS   = $(GLAD_INC) -I$(MAC_PREFIX)/include -I./android/include
    LDLIBS      = -L$(MAC_PREFIX)/lib -lglfw -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
    DEFAULT_ANDROID_SDK := $(HOME)/Library/Android/sdk
    ANDROID_HOST_TAG    := darwin-x86_64
else
    INC_FLAGS   = $(GLAD_INC) -I./android/include
    LDLIBS      = -lglfw -lGL -ldl -lpthread -lm
    DEFAULT_ANDROID_SDK := $(HOME)/Android/Sdk
    ANDROID_HOST_TAG    := linux-x86_64
endif

# 3. Android SDK / NDK Configuration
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

ANDROID_CXXFLAGS     = -Wall -Wextra -std=c++17 -O3 -fPIC -D__ANDROID__ -I./android/include -I$(ANDROID_GLUE_DIR)
ANDROID_CFLAGS       = -O3 -fPIC -I$(ANDROID_GLUE_DIR)
ANDROID_LDFLAGS      = -shared -Wl,-soname,libblackhole.so -u ANativeActivity_onCreate -Wl,-z,max-page-size=16384 \
                       -static-libstdc++ -landroid -lEGL -lGLESv3 -llog -lm

# Header files tracked for automatic recompilation
HEADERS  = Shaders.h ScreenQuad.h KerrCamera.h

# ==============================================================================
# Desktop Compilation Rules
# ==============================================================================

# Rule 1: Link object files into final executable
Black_Hole: Black_Hole.o glad.o
	$(CXX) $(CXXFLAGS) Black_Hole.o glad.o -o Black_Hole $(LDLIBS)

# Rule 2: Compile main.cc (recompiles if main.cc or any .h changes)
Black_Hole.o: main.cc $(HEADERS)
	$(CXX) $(CXXFLAGS) $(INC_FLAGS) -c main.cc -o Black_Hole.o

# Rule 3: Compile GLAD C loader
glad.o: glad/src/glad.c
	$(CC) $(CFLAGS) $(GLAD_INC) -c glad/src/glad.c -o glad.o

# Rule 4: Build and run immediately
run: Black_Hole
	./Black_Hole

# Rule 5: Clean desktop build artifacts
clean:
	rm -f Black_Hole.o glad.o Black_Hole

# ==============================================================================
# Android APK Compilation Rules
# ==============================================================================

.PHONY: android apk android-clean android-install android-check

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

ANDROID_SKYBOX_FILES = $(wildcard assets/skybox_milkyway/*.jpg assets/skybox_starmap/*.jpg)

$(ANDROID_APK_OUT): $(ANDROID_SO_FILES) $(ANDROID_KEYSTORE) android/AndroidManifest.xml android/res/values/strings.xml shaders/vertex.glsl shaders/blackhole.glsl $(ANDROID_SKYBOX_FILES)
	@rm -rf $(ANDROID_BUILD_DIR)/apk_assets $(ANDROID_BUILD_DIR)/res.zip $(ANDROID_BUILD_DIR)/unaligned.apk $(ANDROID_BUILD_DIR)/aligned.apk
	@mkdir -p $(ANDROID_BUILD_DIR)/apk_assets/shaders $(ANDROID_BUILD_DIR)/apk_assets/assets/skybox_milkyway $(ANDROID_BUILD_DIR)/apk_assets/assets/skybox_starmap
	@cp shaders/vertex.glsl shaders/blackhole.glsl $(ANDROID_BUILD_DIR)/apk_assets/shaders/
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

android-clean:
	rm -rf $(ANDROID_BUILD_DIR) $(ANDROID_APK_OUT) $(ANDROID_APK_OUT).idsig
