cmake_minimum_required(VERSION 3.16)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(Black_Hole LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Place Black_Hole.exe directly next to shaders/ and assets/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
foreach(OUTPUTCONFIG IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()

find_package(OpenGL REQUIRED)

# Use system/vcpkg/MSYS2 GLFW if installed, otherwise automatically fetch GLFW 3.4
find_package(glfw3 3.3 QUIET)
if(TARGET glfw)
    set(BLACKHOLE_GLFW_TARGET glfw)
elseif(TARGET glfw3)
    set(BLACKHOLE_GLFW_TARGET glfw3)
else()
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    # Disabled here because main.cc exports discrete GPU symbols directly
    set(GLFW_USE_HYBRID_HPG OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        glfw
        URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz
    )
    FetchContent_MakeAvailable(glfw)
    set(BLACKHOLE_GLFW_TARGET glfw)
endif()

add_executable(Black_Hole
    main.cc
    glad/src/glad.c
)

target_include_directories(Black_Hole PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/glad/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(Black_Hole PRIVATE
    ${BLACKHOLE_GLFW_TARGET}
    OpenGL::GL
)

if(WIN32)
    target_compile_definitions(Black_Hole PRIVATE
        _WIN32
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
    )
    if(MSVC)
        target_compile_options(Black_Hole PRIVATE /O2 /W3 /utf-8)
    else()
        target_compile_options(Black_Hole PRIVATE -O3 -Wall -Wextra)
        if(MINGW)
            target_link_options(Black_Hole PRIVATE -static-libgcc -static-libstdc++)
        endif()
    endif()
    set_target_properties(Black_Hole PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    )
elseif(APPLE)
    target_compile_options(Black_Hole PRIVATE -O3 -Wall -Wextra)
else()
    target_compile_options(Black_Hole PRIVATE -O3 -Wall -Wextra)
    target_link_libraries(Black_Hole PRIVATE dl pthread m)
endif()
