# ---------------------------------------------------------------------------
# SimpleGame - macOS build
#
#   make          build (Debug)
#   make run      build + run
#   make release  optimized build
#   make clean    remove build output
#
# Window / input: GLFW 3.4, bundled in SimpleGame/Dependencies/GLFW
# (universal static library - Intel and Apple Silicon). Everything else is a
# system framework (OpenGL, CoreText). Nothing to install.
# ---------------------------------------------------------------------------

CXX      := clang++
SRC_DIR  := SimpleGame
BUILD    := build
TARGET   := $(BUILD)/SimpleGame

SOURCES  := $(wildcard $(SRC_DIR)/*.cpp)
# macOS 전용 Objective-C++이 생기면 함께 빌드한다(지금은 없다)
MM_SOURCES := $(wildcard $(SRC_DIR)/*.mm)
OBJECTS  := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD)/%.o,$(SOURCES)) \
            $(patsubst $(SRC_DIR)/%.mm,$(BUILD)/%.o,$(MM_SOURCES))
DEPS     := $(OBJECTS:.o=.d)

# GLFW 정적 라이브러리와 그것이 기대는 시스템 프레임워크(Cocoa · IOKit · CoreFoundation)
GLFW_DIR := $(SRC_DIR)/Dependencies/GLFW
GLFW_LIB := $(GLFW_DIR)/lib-macos/libglfw3.a

CXXFLAGS := -std=c++17 -I$(SRC_DIR) -Wall -Wno-deprecated-declarations -MMD -MP
LDFLAGS  := $(GLFW_LIB) \
            -framework OpenGL -framework Cocoa -framework IOKit \
            -framework CoreText -framework CoreGraphics -framework CoreFoundation

CONFIG   ?= debug
ifeq ($(CONFIG),release)
  CXXFLAGS += -O2 -DNDEBUG
else
  CXXFLAGS += -g -O0
endif

.PHONY: all run release shot clean

all: $(TARGET) $(BUILD)/Shaders $(BUILD)/Monitor $(BUILD)/Models

$(TARGET): $(OBJECTS) $(GLFW_LIB)
	$(CXX) $(OBJECTS) $(LDFLAGS) -o $@

$(BUILD)/%.o: $(SRC_DIR)/%.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRC_DIR)/%.mm | $(BUILD)
	$(CXX) $(CXXFLAGS) -fobjc-arc -c $< -o $@

# The program loads shaders from ./Shaders, so mirror them next to the binary.
$(BUILD)/Shaders: $(wildcard $(SRC_DIR)/Shaders/*)
	@mkdir -p $(BUILD)
	@rm -rf $(BUILD)/Shaders
	@cp -R $(SRC_DIR)/Shaders $(BUILD)/Shaders
	@touch $(BUILD)/Shaders

# 모니터 대시보드도 같은 자리에서 읽는다.
$(BUILD)/Monitor: $(wildcard $(SRC_DIR)/Monitor/*)
	@mkdir -p $(BUILD)
	@rm -rf $(BUILD)/Monitor
	@cp -R $(SRC_DIR)/Monitor $(BUILD)/Monitor
	@touch $(BUILD)/Monitor

# 3D 모델(OBJ · .anim · parts.txt …)도 ./Models에서 읽는다. 하위 폴더까지 통째로.
$(BUILD)/Models: $(shell find $(SRC_DIR)/Models -type f 2>/dev/null)
	@mkdir -p $(BUILD)
	@rm -rf $(BUILD)/Models
	@cp -R $(SRC_DIR)/Models $(BUILD)/Models
	@touch $(BUILD)/Models

$(BUILD):
	@mkdir -p $(BUILD)

run: all
	cd $(BUILD) && ./SimpleGame

# 개발용 캡처: 정해진 경로를 걸어다닌 뒤 프레임버퍼를 저장하고 종료한다.
# 화면 기록 권한 없이 렌더링 결과를 확인할 수 있다.
shot: all
	cd $(BUILD) && ./SimpleGame --shot shot.ppm
	python3 tools/ppm2png.py $(BUILD)/shot.ppm $(BUILD)/shot.png

release:
	@$(MAKE) CONFIG=release

clean:
	rm -rf $(BUILD)

-include $(DEPS)
