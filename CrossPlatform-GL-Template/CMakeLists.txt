cmake_minimum_required(VERSION 3.16)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(CrossPlatformApp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
foreach(OUTPUTCONFIG IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${CMAKE_CURRENT_SOURCE_DIR}")
endforeach()

find_package(OpenGL REQUIRED)

find_package(glfw3 3.3 QUIET)
if(TARGET glfw)
    set(APP_GLFW_TARGET glfw)
elseif(TARGET glfw3)
    set(APP_GLFW_TARGET glfw3)
else()
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(GLFW_USE_HYBRID_HPG OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        glfw
        URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz
    )
    FetchContent_MakeAvailable(glfw)
    set(APP_GLFW_TARGET glfw)
endif()

add_executable(CrossPlatformApp
    platform/main.cc
    glad/src/glad.c
)

target_include_directories(CrossPlatformApp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/glad/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(CrossPlatformApp PRIVATE
    ${APP_GLFW_TARGET}
    OpenGL::GL
)

if(WIN32)
    target_compile_definitions(CrossPlatformApp PRIVATE
        _WIN32
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
    )
    if(MSVC)
        target_compile_options(CrossPlatformApp PRIVATE /O2 /W3 /utf-8)
    else()
        target_compile_options(CrossPlatformApp PRIVATE -O3 -Wall -Wextra)
        if(MINGW)
            target_link_options(CrossPlatformApp PRIVATE -static-libgcc -static-libstdc++)
        endif()
    endif()
    set_target_properties(CrossPlatformApp PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    )
elseif(APPLE)
    target_compile_options(CrossPlatformApp PRIVATE -O3 -Wall -Wextra)
else()
    target_compile_options(CrossPlatformApp PRIVATE -O3 -Wall -Wextra)
    target_link_libraries(CrossPlatformApp PRIVATE dl pthread m)
endif()
