# Renderer

A real-time OpenGL 4.6 renderer written in modern C++, built up step by step from Blinn-Phong lighting to physically based rendering.

![screenshot](docs/screenshot.png)

## Features

- [x] Fly camera, Blinn-Phong lighting, gamma correction, MSAA
- [x] glTF 2.0 model loading (`.gltf` / `.glb`): node hierarchy, base-colour textures and factors, sRGB textures, bounds-checked against malformed files
- [ ] Shadow mapping
- [ ] Dear ImGui debug panel
- [ ] PBR materials with image-based lighting
- [ ] Deferred shading
- [ ] HDR and bloom

## Build

Requirements: CMake 3.24+, a C++20 compiler (Visual Studio 2022 on Windows), and a GPU with OpenGL 4.6. Dependencies (GLFW, GLM, GLEW, tinygltf) are fetched automatically.

```sh
cmake -S . -B build
cmake --build build --config Release
./build/Release/renderer                          # sample cube
./build/Release/renderer path/to/model.glb        # any glTF 2.0 model
./build/Release/renderer --screenshot out.png     # render one frame to a PNG and exit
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
src/        C++ sources (main loop, camera, shader wrapper, glTF model)
shaders/    GLSL shaders
assets/     Sample models
docs/       README images
```

## Credits

- [Cube](assets/models/Cube) sample model by Norbert Nopper, from the [Khronos glTF sample models](https://github.com/KhronosGroup/glTF-Sample-Models/tree/master/2.0/Cube).
- [tinygltf](https://github.com/syoyo/tinygltf) for glTF parsing and image decoding.
