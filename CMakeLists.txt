cmake_minimum_required(VERSION 3.24)
project(Renderer LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Some dependencies declare very old cmake_minimum_required versions that CMake 4 rejects.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

include(FetchContent)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)

FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE)

set(glew-cmake_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ONLY_LIBS ON CACHE BOOL "" FORCE)
FetchContent_Declare(glew GIT_REPOSITORY https://github.com/Perlmint/glew-cmake.git GIT_TAG glew-cmake-2.2.0 GIT_SHALLOW TRUE)

set(TINYGLTF_BUILD_LOADER_EXAMPLE OFF CACHE BOOL "" FORCE)
set(TINYGLTF_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(tinygltf GIT_REPOSITORY https://github.com/syoyo/tinygltf.git GIT_TAG v2.9.6 GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(glfw glm glew tinygltf)

add_executable(renderer src/main.cpp src/Shader.cpp src/Model.cpp)
target_link_libraries(renderer PRIVATE glfw glm::glm libglew_static tinygltf)
# shortcut: shaders/assets load from the source tree, switch to copying them next to the exe when packaging a release.
target_compile_definitions(renderer PRIVATE
  SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders/"
  ASSET_DIR="${CMAKE_SOURCE_DIR}/assets/")

if(MSVC)
  target_compile_options(renderer PRIVATE /W4 /permissive-)
  set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT renderer)
else()
  target_compile_options(renderer PRIVATE -Wall -Wextra)
endif()
