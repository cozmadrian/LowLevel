# 1. Configuration variables
CXX = g++
CC  = gcc
CXXFLAGS = -w -Wall -Wextra -std=c++17 -O3 -fopenmp
CFLAGS   = -O3

# 1b. Intel MKL Parameters (Absolute Paths avec retours à la ligne)
MKL_INC  = -I/opt/intel/oneapi/mkl/latest/include
MKL_LIBS = -L/opt/intel/oneapi/mkl/latest/lib/intel64 \
           -L/opt/intel/oneapi/compiler/latest/lib \
           -Wl,-rpath,/opt/intel/oneapi/mkl/latest/lib/intel64 \
           -Wl,-rpath,/opt/intel/oneapi/compiler/latest/lib \
           -lmkl_rt -liomp5 -lpthread -lm -ldl

# 2. For python, numpy, Eigen3 and ldfgs

PYTHON_INC  = $(shell python3.14-config --cflags --embed)
PYTHON_LIBS = $(shell python3.14-config --ldflags --embed)
NUMPY_INC   = -I$(shell python3.14 -c "import numpy; print(numpy.get_include())")
EIGEN_INC   = -I/usr/include/eigen3
LDLIBS 		= -lglfw -lGL
GLAD_INC = -I./glad/include


# all the flags for inclusion unites
ALL_INCLUDES = $(PYTHON_INC) $(NUMPY_INC) $(MKL_INC) $(EIGEN_INC) $(GLAD_INC)


# ==============================================================================
# Compilation Rules 
# ==============================================================================

# Rule 1 : Final executable depends on the file object .o
Black_Hole: Black_Hole.o glad.o
	$(CXX) $(CXXFLAGS) Black_Hole.o glad.o -o Black_Hole \
		$(PYTHON_LIBS) \
		$(MKL_LIBS)    \
		$(LDLIBS)

# Rule 2 : Transform the .cpp in .o compilation alone with -c
Black_Hole.o: main.cc
	$(CXX) $(CXXFLAGS) $(ALL_INCLUDES) -c main.cc -o Black_Hole.o
	
glad.o: glad/src/glad.c
	$(CC) $(CFLAGS) $(GLAD_INC) -c glad/src/glad.c -o glad.o
	
# Rule 3 : Cleaning the project
clean:
	rm -f Black_Hole.o Black_Hole

