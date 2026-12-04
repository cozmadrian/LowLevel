# 1. Compiler & Flags Configuration
CXX      = g++
CC       = gcc
CXXFLAGS = -Wall -Wextra -std=c++17 -O3
CFLAGS   = -O3

# 2. Includes & Libraries (GLFW, OpenGL, GLAD, vendored stb)
GLAD_INC = -I./glad/include -I./include

ifeq ($(OS),Windows_NT)
    TARGET    = Black_Hole.exe
ifdef MSYSTEM
    WIN_GLFW := $(shell pkg-config --cflags glfw3 2>/dev/null)
    WIN_LIBS := $(shell pkg-config --libs glfw3 2>/dev/null)
    INC_FLAGS = $(GLAD_INC) $(WIN_GLFW)
    ifeq ($(strip $(WIN_LIBS)),)
        LDLIBS = -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
    else
        LDLIBS = $(WIN_LIBS) -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
    endif
else
    INC_FLAGS = $(GLAD_INC)
    LDLIBS    = -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
endif
else
    TARGET   = Black_Hole
    UNAME_S := $(shell uname -s)
    ifeq ($(UNAME_S),Darwin)
        MAC_PREFIX ?= /opt/local
        INC_FLAGS   = $(GLAD_INC) -I$(MAC_PREFIX)/include
        LDLIBS      = -L$(MAC_PREFIX)/lib -lglfw -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
    else
        INC_FLAGS   = $(GLAD_INC)
        LDLIBS      = -lglfw -lGL -ldl -lpthread -lm
    endif
endif

# Header files tracked for automatic recompilation
HEADERS  = Shaders.h ScreenQuad.h KerrCamera.h

# ==============================================================================
# Compilation Rules
# ==============================================================================

.PHONY: all run run-highres clean

all: $(TARGET)

# Rule 1: Link object files into final executable
$(TARGET): Black_Hole.o glad.o
	$(CXX) $(CXXFLAGS) Black_Hole.o glad.o -o $(TARGET) $(LDLIBS)

# Rule 2: Compile main.cc (recompiles if main.cc or any .h changes)
Black_Hole.o: main.cc $(HEADERS)
	$(CXX) $(CXXFLAGS) $(INC_FLAGS) -c main.cc -o Black_Hole.o

# Rule 3: Compile GLAD C loader
glad.o: glad/src/glad.c
	$(CC) $(CFLAGS) $(GLAD_INC) -c glad/src/glad.c -o glad.o

# Rule 4: Build and run immediately
run: $(TARGET)
	./$(TARGET)

# Rule 5: Build and run continuously in Always High-Res GPU benchmark mode
run-highres: $(TARGET)
	./$(TARGET) --always-high-res

# Rule 6: Clean build artifacts
clean:
ifdef MSYSTEM
	rm -f Black_Hole.o glad.o Black_Hole Black_Hole.exe
else ifeq ($(OS),Windows_NT)
	-del /Q Black_Hole.o glad.o Black_Hole.exe 2>NUL
else
	rm -f Black_Hole.o glad.o Black_Hole
endif
