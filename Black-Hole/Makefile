# 1. Compiler & Flags Configuration
CXX      = g++
CC       = gcc
CXXFLAGS = -Wall -Wextra -std=c++17 -O3
CFLAGS   = -O3

# 2. Includes & Libraries (GLFW, OpenGL, GLAD)
GLAD_INC = -I./glad/include
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
    MAC_PREFIX ?= /opt/local
    INC_FLAGS   = $(GLAD_INC) -I$(MAC_PREFIX)/include
    LDLIBS      = -L$(MAC_PREFIX)/lib -lglfw -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
else
    INC_FLAGS   = $(GLAD_INC)
    LDLIBS      = -lglfw -lGL -ldl -lpthread -lm
endif

# Header files tracked for automatic recompilation
HEADERS  = Shaders.h ScreenQuad.h KerrCamera.h

# ==============================================================================
# Compilation Rules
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

# Rule 5: Clean build artifacts
clean:
	rm -f Black_Hole.o glad.o Black_Hole


