# Renderer

A real-time OpenGL 4.6 renderer written in modern C++, built up step by step from Blinn-Phong lighting to physically based rendering.

![A blocky zombie losing its head and arm](docs/zombie.png)

## Features

- [x] Fly camera, gamma correction, MSAA
- [x] Destructible blocky zombie: click a limb to knock it off. Attached parts are kinematic [Jolt Physics](https://github.com/jrouwe/JoltPhysics) bodies that follow an idle animation; a hit part turns into a dynamic rigid body that tumbles and collides with everything else
- [x] Original procedurally generated pixel-art skin with an emissive glow mask, replaceable with your own PNG
- [x] glTF 2.0 model loading (`.gltf` / `.glb`): node hierarchy, base-colour and metallic-roughness textures and factors, sRGB colour / linear data textures, bounds-checked against malformed files
- [x] Shadow mapping: directional sun with a 2048² depth map, slope-scaled bias and 3×3 hardware PCF for soft edges
- [x] [Dear ImGui](https://github.com/ocornut/imgui) debug panel that scales with the window: FPS, sun angle/height/colour/intensity, sky light, floor and zombie material sliders, shadow toggle and bias, reassemble button
- [x] PBR: Cook-Torrance BRDF (GGX, Smith, Schlick Fresnel), glTF metallic-roughness factors and textures, ACES tone mapping
- [x] Procedural sky with a sun disc that lights the scene and shows up in reflections (analytic split-sum environment BRDF), so metals reflect the sky
- [ ] Image-based lighting from HDR environment maps
- [ ] Deferred shading
- [ ] HDR and bloom

## Build

Requirements: CMake 3.24+, a C++20 compiler (Visual Studio 2022 on Windows), and a GPU with OpenGL 4.6. Dependencies (GLFW, GLM, GLEW, tinygltf, Jolt Physics, Dear ImGui) are fetched automatically.

```sh
cmake -S . -B build
cmake --build build --config Release
./build/Release/renderer                          # zombie demo
./build/Release/renderer path/to/model.glb        # view any glTF 2.0 model instead
./build/Release/renderer --screenshot out.png     # render to a PNG and exit
```

### Custom skins

```sh
./build/Release/renderer --export-skin my-skin.png   # write the built-in skin as a 48x68 template
./build/Release/renderer --skin my-skin.png          # use your edited version
```

Each body part has one horizontal strip in the template, with its faces left to right: front, back, left, right, top, bottom. Fully transparent pixels glow.

## Controls

| Input | Action |
|---|---|
| Left click | Knock off the part under the cursor (click the torso to topple everything; click loose parts to kick them) |
| R | Reassemble the zombie |
| Right mouse (hold) | Look around |
| W A S D | Move |
| Q / E | Down / up |
| Esc | Quit |

Clicks and keys over the debug panel go to the panel, not the scene.

## Project layout

```
src/        C++ sources (main loop, camera, shaders, glTF model, physics wrapper, zombie, shadow map)
shaders/    GLSL shaders
assets/     Sample models
docs/       README images
```

## Credits

- [Cube](assets/models/Cube) sample model by Norbert Nopper, from the [Khronos glTF sample models](https://github.com/KhronosGroup/glTF-Sample-Models/tree/master/2.0/Cube).
- [tinygltf](https://github.com/syoyo/tinygltf) for glTF parsing and image decoding.
- [Jolt Physics](https://github.com/jrouwe/JoltPhysics) for rigid-body simulation.
- [Dear ImGui](https://github.com/ocornut/imgui) for the debug panel.
