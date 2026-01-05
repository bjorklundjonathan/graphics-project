cmake_minimum_required (VERSION 3.13)


# Workaround for the lab computers.
if (WIN32)
  set (LUGGCGL_TMP_DIR ${CMAKE_SOURCE_DIR}/../Temp)
  if (NOT EXISTS ${LUGGCGL_TMP_DIR})
    file (MAKE_DIRECTORY ${LUGGCGL_TMP_DIR})
  endif ()
  set (ENV{TMP} ${LUGGCGL_TMP_DIR})
endif ()


# Set project attributes.
project(
  raytracer
  VERSION 2021.0
  DESCRIPTION [[Repository for the first assignment of Computer Graphics course EDAN35 at Lund University, Sweden.]]
  HOMEPAGE_URL [[https://github.com/LUGGPublic/Lab1-RayTracing]]
  LANGUAGES CXX C
)

# Configure the config.hpp file
set(MSAA_RATE 4)
set(WIDTH 1024)
set(HEIGHT 1024)
set(ROOT_DIR ${CMAKE_SOURCE_DIR})
configure_file(core/config.hpp.in ${CMAKE_BINARY_DIR}/config.hpp)


# Set build type.
set (CMAKE_CONFIGURATION_TYPES [[Debug;Release;RelWithDebInfo]])
if (NOT CMAKE_BUILD_TYPE)
  set (
    CMAKE_BUILD_TYPE
    [[Release]]
    CACHE STRING
    "Choose the type of build, options are: ${CMAKE_CONFIGURATION_TYPES}."
    FORCE
  )
endif (NOT CMAKE_BUILD_TYPE)
set_property (CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS ${CMAKE_CONFIGURATION_TYPES})

# Set up the executable.
add_executable(raytracer)
target_sources(
  raytracer
  PRIVATE
    [[main.cpp]]
    [[stb_image.h]]
    [[stb_image_write.h]]
    [[swCamera.cpp]]
    [[swCamera.h]]
    [[swCamera.cpp]]
    [[swCamera.h]]
    [[swIntersection.cpp]]
    [[swIntersection.h]]
    [[swMaterial.h]]
    [[swPrimitive.h]]
    [[swRay.h]]
    [[swScene.cpp]]
    [[swScene.h]]
    [[swSphere.cpp]]
    [[swSphere.h]]
    [[swTriangle.cpp]]
    [[swTriangle.h]]
    [[swVec3.h]]
)
target_compile_definitions(
  raytracer
  PRIVATE
    $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_ID:MSVC>>:NOMINMAX>
)
target_compile_features(raytracer PRIVATE cxx_std_11)
target_compile_options(
  raytracer
  PRIVATE
    $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CXX_COMPILER_ID:MSVC>>:/utf-8;/Zc:__cplusplus>
)
# Find OpenMP and link it to the target
find_package(OpenMP REQUIRED)
if(OpenMP_CXX_FOUND)
  target_link_libraries(raytracer PRIVATE OpenMP::OpenMP_CXX)
endif()

# Add the core library
add_subdirectory(core)
target_link_libraries(raytracer PRIVATE bonobo)

# Add glad for OpenGL loading
include(FetchContent)
FetchContent_Declare(
    glad
    GIT_REPOSITORY https://github.com/Dav1dde/glad.git
    GIT_TAG v0.1.36
)
FetchContent_MakeAvailable(glad)
target_link_libraries(raytracer PRIVATE glad)

# Add GLFW for windowing
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.3.8
)
FetchContent_MakeAvailable(glfw)
target_link_libraries(raytracer PRIVATE glfw)

# Find and link OpenGL
find_package(OpenGL REQUIRED)
target_link_libraries(raytracer PRIVATE OpenGL::GL)

# Add ImGui
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.89.9
)
FetchContent_MakeAvailable(imgui)
target_sources(
  raytracer
  PRIVATE
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(raytracer PRIVATE ${imgui_SOURCE_DIR})

# Copy the shaders folder to the build output directory
file(COPY ${CMAKE_SOURCE_DIR}/shaders
     DESTINATION ${CMAKE_BINARY_DIR})