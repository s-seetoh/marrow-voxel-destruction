cmake_minimum_required(VERSION 3.24)
project(Marrow VERSION 1.0.0 LANGUAGES CXX C)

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

# Match our dynamic MSVC runtime (/MD); Jolt defaults to the static one. Skip its samples/tests/tools, and its
# /Wall /WX, which turns any new warning from a newer compiler (e.g. on CI) into a build failure.
foreach(opt USE_STATIC_MSVC_RUNTIME_LIBRARY INTERPROCEDURAL_OPTIMIZATION ENABLE_OBJECT_STREAM ENABLE_INSTALL ENABLE_ALL_WARNINGS
            TARGET_UNIT_TESTS TARGET_HELLO_WORLD TARGET_PERFORMANCE_TEST TARGET_SAMPLES TARGET_VIEWER)
  set(${opt} OFF CACHE BOOL "" FORCE)
endforeach()
# Without this Jolt exports _HAS_EXCEPTIONS=0 to us, which breaks std::exception messages in our code.
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "" FORCE)
FetchContent_Declare(JoltPhysics GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git GIT_TAG v5.3.0 GIT_SHALLOW TRUE
                     SOURCE_SUBDIR Build)

FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.8 GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(glfw glm glew tinygltf JoltPhysics imgui)

# Dear ImGui ships no CMake project; build the core plus the GLFW/OpenGL 3 backends.
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

add_executable(marrow src/main.cpp src/Shader.cpp src/Model.cpp src/Physics.cpp src/Zombie.cpp src/ShadowMap.cpp src/Ballistics.cpp src/Particles.cpp src/Ibl.cpp src/PostFx.cpp src/GBuffer.cpp)
target_link_libraries(marrow PRIVATE glfw glm::glm libglew_static tinygltf Jolt imgui)
# Development fallback for shaderPath(); a packaged build finds the shaders folder next to the exe instead.
target_compile_definitions(marrow PRIVATE
  SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders/")

# Package: cmake --build build --config Release && cpack --config build/CPackConfig.cmake -C Release
# gives a zip with the exe, the shaders, the sample model, the MSVC runtime DLLs and a short readme.
# Everything goes in the "app" component; the dependencies' own install rules (headers, static libs) are left out.
install(TARGETS marrow RUNTIME DESTINATION . COMPONENT app)
install(DIRECTORY shaders/ DESTINATION shaders COMPONENT app)
install(DIRECTORY assets/models/ DESTINATION models COMPONENT app)
install(FILES packaging/README.txt DESTINATION . COMPONENT app)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT app)
include(InstallRequiredSystemLibraries) # vcruntime/msvcp DLLs beside the exe, so no redistributable install is needed
set(CPACK_GENERATOR ZIP)
set(CPACK_COMPONENTS_ALL app)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)           # honour the component list...
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE) # ...in a single zip
set(CPACK_PACKAGE_FILE_NAME "Marrow-${PROJECT_VERSION}-win64")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY ON) # unzips into one Marrow-<version>-win64 folder
include(CPack)

if(MSVC)
  target_compile_options(marrow PRIVATE /W4 /permissive-)
  set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT marrow)
else()
  target_compile_options(marrow PRIVATE -Wall -Wextra)
endif()
