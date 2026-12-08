# Renderer

A real-time OpenGL 4.6 renderer written in modern C++, built up step by step from Blinn-Phong lighting to physically based rendering.

<!-- Add a screenshot or GIF here: ![screenshot](docs/screenshot.png) -->

## Features

- [x] Fly camera, Blinn-Phong lighting, gamma correction, MSAA
- [ ] glTF model loading
- [ ] Shadow mapping
- [ ] Dear ImGui debug panel
- [ ] PBR materials with image-based lighting
- [ ] Deferred shading
- [ ] HDR and bloom

## Build

Requirements: CMake 3.24+, a C++20 compiler (Visual Studio 2022 on Windows), and a GPU with OpenGL 4.6. Dependencies (GLFW, GLM, GLEW) are fetched automatically.

```sh
cmake -S . -B build
cmake --build build --config Release
./build/Release/renderer
```

## Controls

| Input | Action |
|---|---|
| Right mouse (hold) | Look around |
| W A S D | Move |
| Q / E | Down / up |
| Esc | Quit |

## Project layout

```
src/        C++ sources (main loop, camera, shader wrapper)
shaders/    GLSL shaders
```
